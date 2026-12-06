#include "ElslicerRemote.hpp"

#include <algorithm>
#include <ctime>
#include <functional>
#include <map>
#include <memory>
#include <random>
#include <set>
#include <string>
#include <vector>

#include <boost/filesystem.hpp>
#include <boost/log/trivial.hpp>
#include <boost/nowide/fstream.hpp>

#include <wx/base64.h>
#include <wx/image.h>
#include <wx/mstream.h>
#include <wx/timer.h>

#include "libslic3r/AppConfig.hpp"
#include "libslic3r/Model.hpp"
#include "libslic3r/PresetBundle.hpp"
#include "libslic3r/PrintConfig.hpp"
#include "slic3r/Utils/Http.hpp"
#include "ElslicerDialogs.hpp"
#include "ElslicerMakers.hpp"
#include "GLCanvas3D.hpp"
#include "GUI_App.hpp"
#include "PartPlate.hpp"
#include "Plater.hpp"
#include "PrinterWebViewHandler.hpp"

namespace fs = boost::filesystem;
using json   = nlohmann::json;

namespace Slic3r { namespace GUI {

namespace Remote {

namespace {

// The active printer's config when it is a Flashforge with an address, else null.
const DynamicPrintConfig *flashforge_printer()
{
    const DynamicPrintConfig &printer = wxGetApp().preset_bundle->printers.get_edited_preset().config;
    const auto *host = printer.option<ConfigOptionEnum<PrintHostType>>("host_type");
    return host != nullptr && host->value == PrintHostType::htFlashforge && !printer.opt_string("print_host").empty() ? &printer : nullptr;
}

constexpr const char *DEFAULT_RELAY = "https://itzkin.com/remote/";
// The phone counts as watching for this long after its last poll; meanwhile Elslicer polls every second.
constexpr int PHONE_ACTIVE = 60;
// Maker pages stay on the relay for a day; upload them again a little before that.
constexpr int MAKER_FILES_KEEP = 20 * 3600;

// The printer report fields the phone shows. Nothing that names the printer on the network.
const std::set<std::string> PRINTER_FIELDS = {"status",       "printFileName", "printProgress",     "printLayer",   "targetPrintLayer",
                                              "estimatedTime", "printDuration", "leftTemp",          "leftTargetTemp", "rightTemp",
                                              "rightTargetTemp", "nozzleTemps", "nozzleTargetTemps", "platTemp",     "platTargetTemp",
                                              "chamberTemp",  "chamberTargetTemp", "lightStatus",    "errorCode"};

std::string base64url_random(size_t bytes)
{
    std::random_device         rd;
    std::vector<unsigned char> raw(bytes);
    for (unsigned char &b : raw)
        b = static_cast<unsigned char>(rd());
    std::string text = wxBase64Encode(raw.data(), raw.size()).ToStdString();
    for (char &c : text)
        c = c == '+' ? '-' : c == '/' ? '_' : c;
    text.erase(std::remove(text.begin(), text.end(), '='), text.end());
    return text;
}

// Runs what came back from the relay; a mistake in it is logged, never left to end the app.
void guarded(const char *what, const std::function<void()> &fn)
{
    try {
        fn();
    } catch (const std::exception &e) {
        BOOST_LOG_TRIVIAL(error) << "Phone Remote: " << what << " failed: " << e.what();
    }
}

bool app_alive() { return wxTheApp != nullptr && !wxGetApp().is_closing() && wxGetApp().plater() != nullptr; }

class Link
{
public:
    static Link &get()
    {
        static Link link;
        return link;
    }

    bool enabled() const { return wxGetApp().app_config->get_bool("remote_enabled"); }

    std::string token()
    {
        std::string token = wxGetApp().app_config->get("remote_token");
        if (token.size() < 32) {
            token = base64url_random(32);
            wxGetApp().app_config->set("remote_token", token);
        }
        return token;
    }

    std::string relay() const
    {
        const std::string url = wxGetApp().app_config->get("remote_url");
        return url.empty() ? DEFAULT_RELAY : url;
    }

    void set_enabled(bool on)
    {
        wxGetApp().app_config->set_bool("remote_enabled", on);
        m_error.clear();
        if (on)
            start();
        else
            m_timer.Stop();
    }

    void new_link()
    {
        wxGetApp().app_config->set("remote_token", base64url_random(32));
        m_phone_seen = -1;
        m_makers_sent.clear();
        m_state_dirty = true;
    }

    json page_state()
    {
        return {{"type", "remote"},
                {"enabled", enabled()},
                {"link", relay() + "#t=" + token()},
                {"phone_seen", m_phone_seen < 0 ? json() : json(m_phone_seen)},
                {"error", m_error}};
    }

    void start()
    {
        if (!enabled())
            return;
        if (!m_bound) {
            m_bound = true;
            m_timer.Bind(wxEVT_TIMER, [this](wxTimerEvent &) { tick(); });
        }
        m_timer.Start(1000);
    }

private:
    wxTimer     m_timer;
    bool        m_bound{false};
    bool        m_polling{false};
    bool        m_reading_printer{false};
    bool        m_camera_busy{false};
    bool        m_watch{false};
    bool        m_state_dirty{true};
    int         m_phone_seen{-1}; // seconds since the phone last polled, -1 if never
    time_t      m_last_poll{0}, m_last_printer{0}, m_last_camera{0}, m_camera_at{0};
    json        m_printer;        // the last report, cut to PRINTER_FIELDS
    std::string m_error;
    std::map<std::string, time_t> m_makers_sent; // "id@version" -> when its files went up

    bool phone_active() const { return m_phone_seen >= 0 && m_phone_seen < PHONE_ACTIVE; }

    Http with_token(Http http) { return std::move(http.header("X-Remote-Token", token()).timeout_connect(10)); }

    std::string url(const std::string &call, const std::string &name = {}) const
    {
        return relay() + "api.php?a=" + call + (name.empty() ? "" : "&name=" + Http::url_encode(name));
    }

    // --- The poll -------------------------------------------------------------------------------------------------

    void tick()
    {
        if (!enabled() || !app_alive()) {
            m_timer.Stop();
            return;
        }
        const time_t now = std::time(nullptr);
        if (phone_active() && now - m_last_printer >= 3)
            read_printer();
        if (m_watch && phone_active() && now - m_last_camera >= 2)
            take_picture();
        if (!m_polling && now - m_last_poll >= (phone_active() ? 1 : 5))
            poll();
    }

    void poll()
    {
        m_polling   = true;
        m_last_poll = std::time(nullptr);
        json body   = json::object();
        if (m_state_dirty) {
            body["state"] = state();
            m_state_dirty = false;
        }
        with_token(Http::post(url("desk")))
            .header("Content-Type", "application/json")
            .timeout_max(20)
            .set_post_body(body.dump(-1, ' ', false, json::error_handler_t::replace))
            .on_complete([this](std::string reply, unsigned) {
                wxGetApp().CallAfter([this, reply] {
                    m_polling = false;
                    if (app_alive())
                        guarded("poll", [&] { on_poll(reply); });
                });
            })
            .on_error([this](std::string, std::string error, unsigned status) {
                wxGetApp().CallAfter([this, error, status] {
                    m_polling     = false;
                    m_error       = status ? "the relay answered " + std::to_string(status) : error;
                    m_state_dirty = true; // try again with the state next time
                });
            })
            .perform();
    }

    void on_poll(const std::string &reply)
    {
        const json in = json::parse(reply, nullptr, false);
        if (!in.is_object())
            return;
        m_error.clear();
        const bool was_active = phone_active();
        m_phone_seen          = in.value("phone_seen", json()).is_number() ? in["phone_seen"].get<int>() : -1;
        m_watch               = in.value("watch", false);
        if (phone_active() && !was_active)
            m_state_dirty = true; // a phone just came: give it everything
        for (const json &command : in.value("commands", json::array()))
            if (command.is_object())
                run(command);
    }

    // What the phone shows without asking: the printer and the plates.
    json state()
    {
        Plater        *plater = wxGetApp().plater();
        PartPlateList &plates = plater->get_partplate_list();
        json           list   = json::array();
        for (int i = 0; i < plates.get_plate_count(); ++i) {
            PartPlate *plate = plates.get_plate(i);
            list.push_back({{"name", plate->get_plate_name()},
                            {"objects", int(plate->get_objects_on_this_plate().size())},
                            {"sliced", plate->is_slice_result_valid()}});
        }
        const DynamicPrintConfig *printer = flashforge_printer();
        return {{"printer", {{"connected", printer != nullptr},
                             {"name", wxGetApp().preset_bundle->printers.get_edited_preset().name},
                             {"report", m_printer}}},
                {"camera_at", m_camera_at},
                {"plates", list},
                {"current_plate", plates.get_curr_plate_index()},
                {"maker_api", Makers::API}};
    }

    void read_printer()
    {
        const DynamicPrintConfig *printer = flashforge_printer();
        if (printer == nullptr || m_reading_printer)
            return;
        m_reading_printer = true;
        m_last_printer    = std::time(nullptr);
        read_flashforge_details(printer->opt_string("print_host"), printer->opt_string("flashforge_serial_number"),
                                printer->opt_string("printhost_apikey"), [this](bool ok, const std::string &body, const std::string &) {
                                    m_reading_printer = false;
                                    const json parsed = ok ? json::parse(body, nullptr, false) : json();
                                    if (!parsed.is_object())
                                        return;
                                    const json &detail = parsed.contains("detail") ? parsed["detail"] : parsed;
                                    json        kept   = json::object();
                                    for (const std::string &key : PRINTER_FIELDS)
                                        if (detail.contains(key))
                                            kept[key] = detail[key];
                                    if (kept != m_printer) {
                                        m_printer     = kept;
                                        m_state_dirty = true;
                                    }
                                });
    }

    void take_picture()
    {
        const DynamicPrintConfig *printer = flashforge_printer();
        if (printer == nullptr || m_camera_busy)
            return;
        m_camera_busy = true;
        m_last_camera = std::time(nullptr);
        capture_flashforge_photo(printer->opt_string("print_host"), [this](bool ok, const std::string &jpeg64, const std::string &) {
            if (!ok || jpeg64.empty()) {
                m_camera_busy = false;
                return;
            }
            const wxMemoryBuffer jpeg = wxBase64Decode(wxString::FromUTF8(jpeg64));
            put("camera.jpg", std::string(static_cast<const char *>(jpeg.GetData()), jpeg.GetDataLen()), [this](bool ok) {
                m_camera_busy = false;
                if (ok) {
                    m_camera_at   = std::time(nullptr);
                    m_state_dirty = true;
                }
            });
        });
    }

    // --- Talking back ---------------------------------------------------------------------------------------------

    void reply(const json &message)
    {
        with_token(Http::post(url("reply")))
            .header("Content-Type", "application/json")
            .timeout_max(30)
            .set_post_body(message.dump(-1, ' ', false, json::error_handler_t::replace))
            .on_error([](std::string, std::string error, unsigned) { BOOST_LOG_TRIVIAL(warning) << "Phone Remote: reply failed: " << error; })
            .perform();
    }

    void done(const json &command, bool ok, const std::string &error = {}, json extra = json::object())
    {
        extra["type"] = "done";
        extra["to"]   = command.value("id", 0);
        extra["ok"]   = ok;
        if (!error.empty())
            extra["error"] = error;
        reply(extra);
    }

    // Stores a file on the relay; done(ok) on the main thread.
    void put(const std::string &name, std::string bytes, std::function<void(bool)> done)
    {
        with_token(Http::post(url("put", name)))
            .header("Content-Type", "application/octet-stream")
            .timeout_max(300)
            .set_post_body(std::move(bytes))
            .on_complete([done](std::string, unsigned) { wxGetApp().CallAfter([done] { guarded("upload", [&] { done(true); }); }); })
            .on_error([done, name](std::string, std::string error, unsigned) {
                BOOST_LOG_TRIVIAL(warning) << "Phone Remote: upload of " << name << " failed: " << error;
                wxGetApp().CallAfter([done] { guarded("upload", [&] { done(false); }); });
            })
            .perform();
    }

    // Reads a file the phone left on the relay; done(ok, bytes) on the main thread.
    void fetch(const std::string &name, std::function<void(bool, const std::string &)> done)
    {
        with_token(Http::get(url("get", name)))
            .timeout_max(300)
            .size_limit(110u << 20)
            .on_complete([done](std::string body, unsigned) { wxGetApp().CallAfter([done, body] { guarded("download", [&] { done(true, body); }); }); })
            .on_error([done](std::string, std::string error, unsigned) { wxGetApp().CallAfter([done, error] { guarded("download", [&] { done(false, error); }); }); })
            .perform();
    }

    // --- The phone's commands -------------------------------------------------------------------------------------

    // A command the phone got wrong answers with an error; it never takes Elslicer down.
    void run(const json &command)
    {
        try {
            dispatch(command);
        } catch (const std::exception &e) {
            BOOST_LOG_TRIVIAL(error) << "Phone Remote: " << command.value("type", "?") << " failed: " << e.what();
            done(command, false, std::string("Elslicer couldn't do that: ") + e.what());
        }
    }

    void dispatch(const json &command)
    {
        const std::string type = command.value("type", "");
        BOOST_LOG_TRIVIAL(info) << "Phone Remote: " << type;
        if (type == "control")
            control(command);
        else if (type == "light")
            light(command);
        else if (type == "plates")
            plates(command);
        else if (type == "slice")
            slice(command);
        else if (type == "send")
            send(command);
        else if (type == "load")
            load(command);
        else if (type == "makers")
            makers(command);
        else if (type == "maker_open")
            maker_open(command);
        else if (type == "maker_add")
            maker_add(command);
        else if (type == "store_set")
            Makers::store_set(command.value("maker", ""), command.value("key", ""), command.contains("value") ? command["value"] : json());
        else if (type == "ai")
            reply({{"type", "maker_ai"}, {"id", command.contains("ai_id") ? command["ai_id"] : json()},
#ifdef __APPLE__
                   {"error", "The AI service only answers makers opened in Elslicer on the Mac."}});
#else
                   {"error", "The AI service only answers makers opened in Elslicer on the computer."}});
#endif
        else if (type == "hello") {
            m_state_dirty = true;
            done(command, true);
        } else
            done(command, false, "Elslicer doesn't know that command. Update Elslicer.");
    }

    void printer_command(const json &command, const std::string &name, const json &args)
    {
        const DynamicPrintConfig *printer = flashforge_printer();
        if (printer == nullptr)
            return done(command, false, "No Flashforge printer is connected in Elslicer.");
        send_flashforge_control(printer->opt_string("print_host"), printer->opt_string("flashforge_serial_number"),
                                printer->opt_string("printhost_apikey"), name, args,
                                [this, command](bool ok, const std::string &, const std::string &error) {
                                    m_last_printer = 0; // show the effect soon
                                    done(command, ok, error);
                                });
    }

    void control(const json &command)
    {
        const std::string action = command.value("action", "");
        if (action != "pause" && action != "continue" && action != "cancel")
            return done(command, false, "Only pause, continue and cancel work from the phone.");
        if (action == "pause")
            journal_expect_pause();
        printer_command(command, "jobCtl_cmd", {{"jobID", ""}, {"action", action}});
    }

    void light(const json &command) { printer_command(command, "lightControl_cmd", {{"status", command.value("on", false) ? "open" : "close"}}); }

    void plates(const json &command)
    {
        Plater        *plater = wxGetApp().plater();
        PartPlateList &list   = plater->get_partplate_list();
        plater->update_all_plate_thumbnails(true);
        const time_t stamp  = std::time(nullptr);
        json         plates = json::array();
        for (int i = 0; i < list.get_plate_count(); ++i) {
            PartPlate *plate   = list.get_plate(i);
            json       objects = json::array();
            for (ModelObject *object : plate->get_objects_on_this_plate())
                objects.push_back(object->name);
            json entry = {{"name", plate->get_plate_name()}, {"objects", objects}, {"sliced", plate->is_slice_result_valid()}};
            const std::string png = thumbnail_png(plate->thumbnail_data);
            if (!png.empty()) {
                const std::string name = "plates/" + std::to_string(i) + "-" + std::to_string(stamp) + ".png";
                entry["picture"]       = name;
                put(name, png, [](bool) {});
            }
            plates.push_back(entry);
        }
        done(command, true, {}, {{"plates", plates}, {"current", list.get_curr_plate_index()}});
    }

    static std::string thumbnail_png(const ThumbnailData &data)
    {
        if (!data.is_valid())
            return {};
        wxImage image(data.width, data.height);
        image.InitAlpha();
        for (unsigned int r = 0; r < data.height; ++r) {
            const unsigned int row = (data.height - 1 - r) * data.width; // the rows come bottom first
            for (unsigned int c = 0; c < data.width; ++c) {
                const unsigned char *px = data.pixels.data() + 4 * (row + c);
                image.SetRGB(int(c), int(r), px[0], px[1], px[2]);
                image.SetAlpha(int(c), int(r), px[3]);
            }
        }
        wxMemoryOutputStream out;
        if (!image.SaveFile(out, wxBITMAP_TYPE_PNG))
            return {};
        std::string bytes(out.GetSize(), '\0');
        out.CopyTo(bytes.data(), bytes.size());
        return bytes;
    }

    void slice(const json &command)
    {
        Plater   *plater = wxGetApp().plater();
        const int index  = command.value("plate", plater->get_partplate_list().get_curr_plate_index());
        if (index < 0 || index >= plater->get_partplate_list().get_plate_count())
            return done(command, false, "There's no such plate.");
        if (plater->get_partplate_list().get_plate(index)->empty())
            return done(command, false, "That plate is empty.");
        plater->select_plate(index);
        // What the Slice plate button does.
        wxPostEvent(plater, SimpleEvent(EVT_GLTOOLBAR_SLICE_PLATE));
        m_state_dirty = true;
        done(command, true);
    }

    // Sends a plate as the Print button does, with the send window's choices made automatically. The phone asked
    // first; if the printer still shows the last print as finished, it asks whether the bed is clear and sends again.
    void send(const json &command)
    {
        Plater   *plater = wxGetApp().plater();
        const int index  = command.value("plate", plater->get_partplate_list().get_curr_plate_index());
        if (index < 0 || index >= plater->get_partplate_list().get_plate_count())
            return done(command, false, "There's no such plate.");
        if (plater->get_partplate_list().get_plate(index)->empty())
            return done(command, false, "That plate is empty.");
        plater->select_plate(index);
        const std::string error = plater->send_gcode_unattended(index, command.value("bed_clear", false));
        m_state_dirty  = true;
        m_last_printer = 0;
        if (error == "bed_not_clear")
            return done(command, false, "The printer still shows the last print as finished.", {{"ask", "bed_clear"}});
        done(command, error.empty(), error);
    }

    void load(const json &command)
    {
        std::string file = fs::path(command.value("file", "model.stl")).filename().string();
        file.erase(std::remove_if(file.begin(), file.end(), [](char c) { return c == '/' || c == '\\' || c == ':'; }), file.end());
        const std::string name = command.value("name", "");
        if (file.empty() || name.empty())
            return done(command, false, "No file was given.");
        fetch(name, [this, command, file](bool ok, const std::string &bytes) {
            if (!ok)
                return done(command, false, "Elslicer couldn't fetch the file: " + bytes);
            boost::system::error_code ec;
            const fs::path folder = fs::temp_directory_path() / "elslicer-remote";
            fs::create_directories(folder, ec);
            const fs::path path = folder / file;
            {
                boost::nowide::ofstream out(path.string(), std::ios::binary);
                out.write(bytes.data(), std::streamsize(bytes.size()));
            }
            // Only the model: a project's settings would replace the ones on the Mac without asking.
            const std::vector<size_t> loaded = wxGetApp().plater()->load_files({path}, LoadStrategy::LoadModel);
            m_state_dirty = true;
            done(command, !loaded.empty(), loaded.empty() ? "Elslicer couldn't open " + file + "." : std::string());
        });
    }

    void makers(const json &command)
    {
        json list = json::array();
        for (const Makers::Maker &maker : Makers::installed())
            list.push_back({{"id", maker.id}, {"name", maker.name}, {"version", maker.version}});
        done(command, true, {}, {{"makers", list}});
    }

    // Puts the maker's folder on the relay, then tells the phone where it is, with what the page needs at start.
    void maker_open(const json &command)
    {
        const std::vector<Makers::Maker> all   = Makers::installed();
        const Makers::Maker             *maker = Makers::find(all, command.value("maker", ""));
        if (maker == nullptr)
            return done(command, false, "That maker isn't installed in Elslicer.");
        const std::string        prefix = "m/" + maker->id + "/" + maker->version + "/";
        std::vector<std::string> files;
        for (fs::recursive_directory_iterator it(maker->dir), end; it != end; ++it)
            if (fs::is_regular_file(it->status()) && it->path().filename().string()[0] != '.')
                files.push_back(fs::relative(it->path(), maker->dir).generic_string());
        json answer = {{"maker", {{"id", maker->id}, {"name", maker->name}, {"version", maker->version}, {"api", Makers::API}}},
                       {"base", prefix},
                       {"entry", maker->entry},
                       {"files", files},
                       {"printer", maker_printer_info()},
                       {"store", Makers::store(maker->id)}};
        const std::string key  = maker->id + "@" + maker->version;
        const time_t      now  = std::time(nullptr);
        if (m_makers_sent.count(key) && now - m_makers_sent[key] < MAKER_FILES_KEEP)
            return done(command, true, {}, answer);

        auto left   = std::make_shared<size_t>(files.size());
        auto failed = std::make_shared<bool>(false);
        for (const std::string &rel : files) {
            boost::nowide::ifstream in((maker->dir / rel).string(), std::ios::binary);
            std::string bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
            put(prefix + rel, std::move(bytes), [this, command, answer, key, left, failed](bool ok) {
                *failed |= !ok;
                if (--*left > 0)
                    return;
                if (!*failed)
                    m_makers_sent[key] = std::time(nullptr);
                done(command, !*failed, *failed ? "The maker's page couldn't be sent to the phone." : std::string(), answer);
            });
        }
    }

    void maker_add(const json &command)
    {
        fetch(command.value("name", ""), [this, command](bool ok, const std::string &bytes) {
            if (!ok)
                return done(command, false, "Elslicer couldn't fetch the model: " + bytes);
            const json data = json::parse(bytes, nullptr, false);
            if (!data.is_object())
                return done(command, false, "The maker's model couldn't be read.");
            const bool added = add_maker_objects(data);
            m_state_dirty    = true;
            done(command, added, added ? std::string() : "There was nothing to add.");
        });
    }
};

} // namespace

void start() { Link::get().start(); }
bool enabled() { return Link::get().enabled(); }
void set_enabled(bool on) { Link::get().set_enabled(on); }
void new_link() { Link::get().new_link(); }
json page_state() { return Link::get().page_state(); }

} // namespace Remote
}} // namespace Slic3r::GUI
