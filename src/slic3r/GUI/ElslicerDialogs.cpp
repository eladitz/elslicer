#include "ElslicerDialogs.hpp"
#include "ElslicerAI.hpp"
#include "ElslicerMakers.hpp"
#include "ElslicerRemote.hpp"

#include "GUI.hpp"
#include "GUI_App.hpp"
#include "GUI_ObjectList.hpp"
#include "GLToolbar.hpp"
#include "GUI_Utils.hpp"
#include "format.hpp"
#include "I18N.hpp"
#include "MainFrame.hpp"
#include "MsgDialog.hpp"
#include "PartPlate.hpp"
#include "Plater.hpp"
#include "PrinterWebViewHandler.hpp"
#include "Selection.hpp"
#include "Search.hpp"
#include "Tab.hpp"
#include "Widgets/WebView.hpp"

#include "libslic3r/AISetup.hpp"
#include "libslic3r/ColourBands.hpp"
#include "libslic3r/FilamentMixer.hpp"
#include "libslic3r/CustomGCode.hpp"
#include "libslic3r/FoldBox.hpp"
#include "libslic3r/Papercraft.hpp"
#include "libslic3r/PatternPaint.hpp"
#include "libslic3r/GradientDirection.hpp"
#include "libslic3r/HeadReference.hpp"
#include "libslic3r/GCode/ResumeFromLayer.hpp"
#include "libslic3r/libslic3r.h"
#include "libslic3r/Model.hpp"
#include "libslic3r/MeshBoolean.hpp"
#include "libslic3r/NestingDoll.hpp"
#include "libslic3r/PresetBundle.hpp"
#include "libslic3r/Print.hpp"
#include "libslic3r/PrintJournal.hpp"
#include "libslic3r/PrintConfig.hpp"
#include "libslic3r/TriangleMesh.hpp"
#include "libslic3r/TriangleSelector.hpp"
#include "slic3r/Utils/Http.hpp"

#include <set>

#include <boost/algorithm/string/predicate.hpp>
#include <boost/algorithm/string/trim.hpp>
#include <boost/filesystem.hpp>
#include <boost/nowide/fstream.hpp>
#include <boost/log/trivial.hpp>
#include <nlohmann/json.hpp>

#ifdef __APPLE__
#include <CoreFoundation/CoreFoundation.h>
#endif

#include <wx/base64.h>
#include <wx/filedlg.h>
#include <wx/filename.h>
#include <wx/filesys.h>
#include <wx/weakref.h>
#include <wx/image.h>
#include <wx/mstream.h>
#include <wx/utils.h>
#include <wx/secretstore.h>
#include <wx/sizer.h>
#include <wx/timer.h>
#include <wx/webview.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <ctime>
#include <map>
#include <memory>
#include <unordered_map>

using json = nlohmann::json;

namespace Slic3r { namespace GUI {

namespace {

// A dark window holding one page from resources/web/elslicer.
// A page anywhere on disk, such as an installed maker's, rather than one of the app's own.
struct PageFile
{
    boost::filesystem::path path;
};

class WebPageDialog : public DPIDialog
{
public:
    WebPageDialog(const wxString &title, const std::string &page, const wxSize &size)
        : WebPageDialog(title, PageFile{boost::filesystem::path(resources_dir()) / "web/elslicer" / page}, size)
    {}
    WebPageDialog(const wxString &title, const PageFile &page, const wxSize &size)
        : DPIDialog(wxGetApp().mainframe, wxID_ANY, title, wxDefaultPosition, wxDefaultSize, wxCAPTION | wxCLOSE_BOX | wxRESIZE_BORDER)
    {
        SetBackgroundColour(wxColour(24, 25, 28));
        // As a URL, with any spaces in the path (Application Support) escaped.
        const wxString url = wxFileSystem::FileNameToURL(wxFileName(from_u8(boost::filesystem::path(page.path).make_preferred().string())));
        m_browser = WebView::CreateWebView(this, url);
        auto *sizer = new wxBoxSizer(wxVERTICAL);
        if (m_browser != nullptr) {
            sizer->Add(m_browser, 1, wxEXPAND);
            Bind(wxEVT_WEBVIEW_SCRIPT_MESSAGE_RECEIVED, &WebPageDialog::on_script, this, m_browser->GetId());
        }
        SetSizer(sizer);
        SetSize(FromDIP(size));
        CenterOnParent();
    }

    void on_dpi_changed(const wxRect &) override {}

protected:
    virtual void on_message(const std::string &cmd, const json &data) = 0;

    void send(const json &message)
    {
        const std::string text = message.dump(-1, ' ', false, json::error_handler_t::replace);
        WebView::RunScript(m_browser, wxString::FromUTF8("window.fromApp(" + text + ")"));
    }

private:
    void on_script(wxWebViewEvent &evt)
    {
        try {
            const json message = json::parse(evt.GetString().utf8_string());
            const std::string cmd = message.at("cmd").get<std::string>();
            if (cmd == "close") {
                if (IsModal())
                    EndModal(wxID_OK);
                else
                    Close();
            }
            else
                on_message(cmd, message);
        } catch (const std::exception &e) {
            BOOST_LOG_TRIVIAL(error) << "Elslicer dialog: " << e.what();
        }
    }

    wxWebView *m_browser{nullptr};
};

// ---------------------------------------------------------------------------
// Continue from layer
// ---------------------------------------------------------------------------

class ResumeDialog : public WebPageDialog
{
public:
    explicit ResumeDialog(int layer) : WebPageDialog(_L("Continue Print From Layer"), "resume.html", wxSize(640, 720)), m_preselect(layer) {}

protected:
    void on_message(const std::string &cmd, const json &data) override
    {
        if (cmd == "ready") {
            PartPlate *plate = wxGetApp().plater()->get_partplate_list().get_curr_plate();
            if (plate != nullptr && plate->is_slice_result_valid() && boost::filesystem::exists(plate->get_tmp_gcode_path()))
                load(plate->get_tmp_gcode_path(), "Sliced plate", plate_output_name());
            else
                send_state();
        } else if (cmd == "choose_file") {
            wxFileDialog dialog(this, _L("Choose the G-code file of the failed print"), wxEmptyString, wxEmptyString,
                                "G-code (*.gcode)|*.gcode|All files (*.*)|*.*", wxFD_OPEN | wxFD_FILE_MUST_EXIST);
            if (dialog.ShowModal() == wxID_OK) {
                const std::string path = into_u8(dialog.GetPath());
                load(path, boost::filesystem::path(path).filename().string(), path);
            }
        } else if (cmd == "measured") {
            const int layer = ResumeFromLayer::layer_after_measured_height(m_layers, data.at("mm").get<double>());
            send({{"type", "measured"}, {"layer", layer}});
        } else if (cmd == "create") {
            create(data.at("layer").get<int>());
        } else if (cmd == "reveal") {
            desktop_open_any_folder(boost::filesystem::path(m_target).parent_path().string());
        }
    }

private:
    static std::string plate_output_name()
    {
        const std::string name = into_u8(wxGetApp().plater()->get_export_gcode_filename(".gcode", true));
        return name.empty() ? "print.gcode" : name;
    }

    void load(const std::string &path, const std::string &label, const std::string &name_source)
    {
        m_source      = path;
        m_label       = label;
        m_name_source = name_source;
        m_layers      = ResumeFromLayer::scan_layers(path);
        send_state();
    }

    void send_state()
    {
        const DynamicPrintConfig &printer = wxGetApp().preset_bundle->printers.get_edited_preset().config;
        const std::string flavor = printer.opt_serialize("gcode_flavor");
        const std::string model  = printer.opt_string("printer_model");
        m_method = ResumeFromLayer::method_for_printer(flavor, model, m_verified);

        json layers = json::array();
        for (const auto &layer : m_layers)
            layers.push_back(layer.z);

        send({{"type", "state"},
              {"source", m_label},
              {"layers", layers},
              {"preselect", m_preselect},
              {"printer", wxGetApp().preset_bundle->printers.get_edited_preset().name},
              {"method", m_method == ResumeFromLayer::ZMethod::None ? "none" : "ok"},
              {"verified", m_verified}});
    }

    void create(int layer)
    {
        const std::string suggested = ResumeFromLayer::default_target_name(m_name_source, layer);
        wxFileDialog dialog(this, _L("Save the continuation file"), wxEmptyString, from_u8(suggested), "G-code (*.gcode)|*.gcode",
                            wxFD_SAVE | wxFD_OVERWRITE_PROMPT);
        if (dialog.ShowModal() != wxID_OK)
            return;

        ResumeFromLayer::Options options;
        options.source = m_source;
        options.target = into_u8(dialog.GetPath());
        options.layer  = layer;
        options.method = m_method;
        const DynamicPrintConfig &printer = wxGetApp().preset_bundle->printers.get_edited_preset().config;
        if (const auto *area = printer.option<ConfigOptionPoints>("printable_area")) {
            for (const Vec2d &point : area->values) {
                options.bed_x = std::max(options.bed_x, point.x());
                options.bed_y = std::max(options.bed_y, point.y());
            }
        }

        const ResumeFromLayer::Result result = ResumeFromLayer::write_resume_file(options);
        m_target = options.target;
        send({{"type", "result"},
              {"ok", result.ok},
              {"error", result.error},
              {"warnings", result.warnings},
              {"declared_z", result.declared_z},
              {"layers_left", result.layers_left},
              {"file", boost::filesystem::path(m_target).filename().string()}});
    }

    int                                 m_preselect{0};
    std::string                         m_source, m_label, m_name_source, m_target;
    std::vector<ResumeFromLayer::Layer> m_layers;
    ResumeFromLayer::ZMethod            m_method{ResumeFromLayer::ZMethod::None};
    bool                                m_verified{true};
};

// ---------------------------------------------------------------------------
// AI setup
// ---------------------------------------------------------------------------

// Puts a filament on a head, adding heads to the app if it doesn't have that many yet.
void set_head_filament(size_t head, const std::string &preset, const std::string &colour)
{
    PresetBundle &bundle = *wxGetApp().preset_bundle;
    Plater       *plater = wxGetApp().plater();
    if (bundle.filament_presets.size() <= head) {
        for (size_t count = bundle.filament_presets.size() + 1; count <= head + 1; ++count)
            bundle.set_num_filaments(unsigned(count), Plater::get_next_color_for_filament().GetAsString(wxC2S_HTML_SYNTAX).ToStdString());
        plater->on_filament_count_change(head + 1);
    }
    bundle.set_filament_preset(head, preset);
    plater->on_filament_change(head);
    if (wxColour(colour).IsOk())
        for (const char *key : {"filament_colour", "filament_multi_colour"})
            if (auto *list = bundle.project_config.option<ConfigOptionStrings>(key); list != nullptr && head < list->values.size())
                list->values[head] = colour;
}

void refresh_filaments()
{
    Plater *plater = wxGetApp().plater();
    plater->update_filament_colors_in_full_config();
    plater->sidebar().obj_list()->update_filament_colors();
    plater->sidebar().update_all_preset_comboboxes();
    plater->sidebar().update_dynamic_filament_list();
    plater->update_project_dirty_from_presets();
    wxGetApp().preset_bundle->export_selections(*wxGetApp().app_config);
    plater->update();
}

// What the local mesh says about the job. The mesh itself never leaves the Mac.
json model_facts()
{
    json   objects = json::array();
    const Model &model = wxGetApp().plater()->model();
    for (const ModelObject *object : model.objects) {
        if (object->instances.empty())
            continue;
        TriangleMesh mesh = object->raw_mesh();
        object->instances.front()->transform_mesh(&mesh);
        const indexed_triangle_set &its = mesh.its;
        if (its.indices.empty())
            continue;

        const BoundingBoxf3 box = mesh.bounding_box();
        const double        bed_level = box.min.z() + 0.1;
        double total = 0., overhang = 0., on_bed = 0.;
        for (const stl_triangle_vertex_indices &face : its.indices) {
            const Vec3d a = its.vertices[face[0]].cast<double>(), b = its.vertices[face[1]].cast<double>(), c = its.vertices[face[2]].cast<double>();
            const Vec3d cross = (b - a).cross(c - a);
            const double area = cross.norm() / 2.;
            if (area <= 0.)
                continue;
            total += area;
            const double down = -cross.z() / cross.norm();
            if (down > 0.7) { // facing down by more than 45 degrees
                if (a.z() < bed_level && b.z() < bed_level && c.z() < bed_level)
                    on_bed += area * down;
                else
                    overhang += area;
            }
        }
        const Vec3d size = box.size();
        objects.push_back({{"name", object->name},
                           {"size_mm", {size.x(), size.y(), size.z()}},
                           {"volume_cm3", its_volume(its) / 1000.},
                           {"triangles", its.indices.size()},
                           {"overhang_percent_of_surface", total > 0. ? 100. * overhang / total : 0.},
                           {"bed_contact_mm2", on_bed},
                           {"parts_starting_in_mid_air", AISetup::mid_air_starts(its)},
                           {"on_head", object->config.has("extruder") ? object->config.extruder() : 1}});
    }
    return objects;
}

std::string time_stamp(const char *format)
{
    char stamp[32];
    const std::time_t now = std::time(nullptr);
    std::strftime(stamp, sizeof(stamp), format, std::localtime(&now));
    return stamp;
}

// Puts settings into a new print preset named prefix + the time. Returns those the app overruled.
json load_print_changes(const std::vector<std::pair<std::string, std::string>> &changes, const std::string &prefix)
{
    Tab *tab = wxGetApp().get_tab(Preset::TYPE_PRINT);
    if (tab == nullptr)
        return json::array();
    const DynamicPrintConfig &current = wxGetApp().preset_bundle->prints.get_edited_preset().config;
    DynamicPrintConfig config;
    for (const auto &[key, value] : changes) {
        // List settings keep one value per nozzle, so every nozzle gets the new value.
        std::string text = value;
        if (const auto *list = dynamic_cast<const ConfigOptionVectorBase *>(current.option(key)))
            for (size_t i = 1; i < list->size(); ++i)
                text += "," + value;
        config.set_deserialize_strict(key, text);
    }
    tab->load_config(config);

    // The app can overrule a value while applying it, so say so if one didn't stay.
    json dropped = json::array();
    const DynamicPrintConfig &applied = wxGetApp().preset_bundle->prints.get_edited_preset().config;
    for (const std::string &key : config.keys())
        if (const ConfigOption *option = applied.option(key); option == nullptr || !(*option == *config.option(key))) {
            const ConfigOptionDef *def = print_config_def.get(key);
            dropped.push_back(def != nullptr ? def->label : key);
        }
    tab->save_preset(prefix + time_stamp("%Y-%m-%d %H.%M.%S"));
    return dropped;
}

std::string journal_folder()
{
    return (boost::filesystem::path(data_dir()) / "print_journal").string();
}

std::string current_printer()
{
    return wxGetApp().preset_bundle->printers.get_edited_preset().name;
}

std::vector<std::string> current_materials(const DynamicPrintConfig &full)
{
    const auto *types = full.option<ConfigOptionStrings>("filament_type");
    return types != nullptr ? types->values : std::vector<std::string>{};
}

// A new journal entry describing what the app is set to right now.
json new_journal_record(const std::string &file, const std::string &model_name)
{
    const DynamicPrintConfig full = wxGetApp().preset_bundle->full_config();
    return {{"id", time_stamp("%Y%m%d-%H%M%S")},
            {"when", time_stamp("%Y-%m-%d %H:%M")},
            {"created", std::int64_t(std::time(nullptr))},
            {"file", file},
            {"model", model_name},
            {"printer", current_printer()},
            {"materials", current_materials(full)},
            {"settings", PrintJournal::settings_from(full)},
            {"photos", json::array()}};
}

// Checks a suggested change against this printer and describes it for a page.
json describe_change(const std::string &key, const std::string &value, const PrintJournal::Settings &current, std::vector<std::pair<std::string, std::string>> *accepted)
{
    const DynamicPrintConfig &printer = wxGetApp().preset_bundle->printers.get_edited_preset().config;
    const auto *nozzle    = printer.option<ConfigOptionFloats>("nozzle_diameter");
    const auto *max_speed = printer.option<ConfigOptionFloats>("machine_max_speed_x");
    const AISetup::CheckedChange checked = AISetup::check_change(key, value, nozzle != nullptr ? nozzle->get_at(0) : 0.,
                                                                 max_speed != nullptr ? max_speed->get_at(0) : 0., nozzle != nullptr ? int(nozzle->size()) : 0);
    if (checked.accepted && accepted != nullptr)
        accepted->emplace_back(key, checked.value);
    const ConfigOptionDef *def  = print_config_def.get(key);
    const auto             now  = current.find(key);
    return {{"label", def != nullptr ? def->label : key},
            {"before", now != current.end() ? now->second : ""},
            {"after", checked.value},
            {"accepted", checked.accepted},
            {"note", checked.note}};
}

const char *const REVIEW_PROMPT =
    "You look at photos of a finished or stopped 3D print and say what went wrong and how to prevent it next time. Call report_print right away.\n\n"
    "photo_sources says where each photo came from, in order. The printer camera sees one side from a fixed spot at 640x480, with a strong blue tint and overexposed areas, so don't judge colour from it, and the print is usually still on the bed with its supports. "
    "Photos from the user are close-ups or other angles, and may show the print off the bed with supports removed. Judge each side from the best photo of it. So:\n"
    "- Report only what you can see, and say what you couldn't judge in not_visible. Don't guess about the far side, fine surface finish or strength.\n"
    "- Supports and purge towers are meant to be there. Rough support is not a defect.\n"
    "- If the print isn't visible in any photo, set overall to unknown and report no defects.\n"
    "- A printer status other than completed means it stopped early. Say what the photo suggests about why, if anything.\n"
    "- What the user wrote in user_note is first-hand and outranks what the photo seems to show.\n"
    "- past_prints lists earlier results on this printer. If a change was already tried and the same problem came back, say so and suggest something else. "
    "A defect marked wrong was a mistake in an earlier reading, so don't repeat it without clear evidence.\n\n"
    "For each defect, evidence says where in the photo you see it, cause is the most likely reason given the settings, and prevention says what to do next time in plain words a beginner understands. "
    "changes lists only settings from the allowed list that would help, in the slicer's own format such as \"0.2\", \"15%\", \"1\" for on. "
    "Leave changes empty when the fix isn't a setting, such as cleaning the bed or drying filament.";

json review_tool()
{
    const json text = {{"type", "string"}};
    const auto object_of = [](const json &properties) {
        json required = json::array();
        for (const auto &property : properties.items())
            required.push_back(property.key());
        return json{{"type", "object"}, {"additionalProperties", false}, {"required", required}, {"properties", properties}};
    };
    const json change = object_of({{"key", {{"type", "string"}, {"enum", AISetup::allowed_keys()}}}, {"value", text}});
    const json defect = object_of({{"name", {{"type", "string"},
                                             {"enum", {"detached from bed", "spaghetti", "layer shift", "warping", "stringing", "blobs", "under-extrusion", "over-extrusion",
                                                       "layer lines", "seam", "first layer", "overhang droop", "support failed", "support stuck to part", "colour mixing", "other"}}}},
                                   {"severity", {{"type", "string"}, {"enum", {"minor", "visible", "bad"}}}},
                                   {"evidence", text},
                                   {"cause", text},
                                   {"prevention", text},
                                   {"changes", {{"type", "array"}, {"items", change}}}});
    return {{"name", "report_print"},
            {"description", "Report what the photos show about this print."},
            {"strict", true},
            {"input_schema", object_of({{"overall", {{"type", "string"}, {"enum", {"good", "minor problems", "bad", "failed", "unknown"}}}},
                                        {"summary", text},
                                        {"not_visible", text},
                                        {"defects", {{"type", "array"}, {"items", defect}}}})}};
}

json find_record(const std::string &id)
{
    for (json &record : PrintJournal::load_all(journal_folder()))
        if (record.value("id", "") == id)
            return std::move(record);
    return nullptr;
}

const size_t MAX_OWN_PHOTOS = 3;

bool is_camera_photo(const std::string &name)
{
    return name.find("-camera") != std::string::npos;
}

// A file name not used by this record yet.
std::string new_photo_name(const json &record, const std::string &kind)
{
    const std::vector<std::string> photos = record.value("photos", std::vector<std::string>{});
    for (int number = 1;; ++number) {
        const std::string name = record.value("id", "") + "-" + kind + "-" + std::to_string(number) + ".jpg";
        if (std::find(photos.begin(), photos.end(), name) == photos.end())
            return name;
    }
}

// Copies a photo as a JPEG small enough to send. Phones often save HEIC, which only macOS's own tool reads here.
bool import_photo(const wxString &from, const boost::filesystem::path &to)
{
    const int longest_side = 1568; // the API scales anything larger down anyway
#ifdef __APPLE__
    const std::string source = into_u8(from), target = to.string(), side = std::to_string(longest_side);
    const char *const command[] = {"/usr/bin/sips", "-s", "format", "jpeg", "-s", "formatOptions", "85", "-Z", side.c_str(), source.c_str(), "--out", target.c_str(), nullptr};
    return wxExecute(command, wxEXEC_SYNC | wxEXEC_NODISABLE) == 0 && boost::filesystem::exists(to);
#else
    wxImage image;
    if (!image.LoadFile(from) || !image.IsOk())
        return false;
    const double scale = double(longest_side) / std::max(image.GetWidth(), image.GetHeight());
    if (scale < 1.)
        image.Rescale(int(image.GetWidth() * scale), int(image.GetHeight() * scale), wxIMAGE_QUALITY_HIGH);
    return image.SaveFile(wxString::FromUTF8(to.string()), wxBITMAP_TYPE_JPEG);
#endif
}

// Reads the record's photos with Claude in one request. Calls done on the main thread with an empty string if it worked.
void analyse_record(const std::string &id, std::function<void(const std::string &)> done)
{
    json record = find_record(id);
    if (!AI::usable("setup") || record.is_null()) {
        done(record.is_null() ? "This print is no longer in the journal." : "No AI service is set up, so the photo wasn't analysed. Choose one in AI Setup.");
        return;
    }
    const std::vector<std::string> photos = record.value("photos", std::vector<std::string>{});
    if (photos.empty()) {
        done("There's no photo to analyse yet.");
        return;
    }

    json content = json::array();
    json photo_sources = json::array();
    for (size_t i = 0; i < photos.size(); ++i) {
        photo_sources.push_back(is_camera_photo(photos[i]) ? "printer camera" : "user");
        boost::nowide::ifstream file((boost::filesystem::path(journal_folder()) / photos[i]).string(), std::ios::binary);
        const std::string bytes((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
        content.push_back({{"type", "image"},
                           {"source", {{"type", "base64"}, {"media_type", "image/jpeg"}, {"data", wxBase64Encode(bytes.data(), bytes.size()).ToStdString()}}}});
    }

    const PrintJournal::Settings settings = record.value("settings", PrintJournal::Settings{});
    json relevant = json::object();
    for (const std::string &name : AISetup::allowed_keys())
        if (const auto found = settings.find(name); found != settings.end())
            relevant[name] = found->second;
    json others = PrintJournal::load_all(journal_folder());
    others.erase(std::remove_if(others.begin(), others.end(), [&id](const json &other) { return other.value("id", "") == id; }), others.end());
    const std::vector<std::string> materials = record.value("materials", std::vector<std::string>{});
    const json facts = {{"file", record.value("file", "")},
                        {"model", record.value("model", "")},
                        {"printer", record.value("printer", "")},
                        {"materials", materials},
                        {"printer_status", record.value("status", "")},
                        {"layer_reached", record.value("layer", 0)},
                        {"layers_in_all", record.value("layers", 0)},
                        {"user_note", record.value("note", "")},
                        {"photo_sources", photo_sources},
                        {"settings", relevant},
                        {"past_prints", PrintJournal::lessons_for(others, record.value("printer", ""), materials, settings, AISetup::allowed_keys())}};
    content.push_back({{"type", "text"}, {"text", "Review this print.\n" + facts.dump(1, ' ', false, json::error_handler_t::replace)}});

    AI::Request request;
    // Thinking counts towards this and can't be turned off on some models.
    request.max_tokens = 16000;
    request.system     = REVIEW_PROMPT;
    // Some models refuse a forced tool choice, so the prompt asks for the call.
    request.tools      = json::array({review_tool()});
    request.messages   = json::array({{{"role", "user"}, {"content", content}}});
    request.timeout_s  = 180;
    AI::chat(AI::choice("setup"), request, [id, done](const AI::Reply &reply) {
        if (!reply.ok)
            return done(reply.error);
        json updated = find_record(id);
        if (updated.is_null())
            return done("This print is no longer in the journal.");
        for (const json &block : reply.content)
            if (block.value("type", "") == "tool_use") {
                updated["report"] = block["input"];
                if (reply.cost_known)
                    updated["cost"] = updated.value("cost", 0.) + reply.cost;
                PrintJournal::save(journal_folder(), updated);
                return done("");
            }
        done("The AI sent a reply this version can't read.");
    });
}

const DynamicPrintConfig *flashforge_printer()
{
    const DynamicPrintConfig &printer = wxGetApp().preset_bundle->printers.get_edited_preset().config;
    const auto *host = printer.option<ConfigOptionEnum<PrintHostType>>("host_type");
    return host != nullptr && host->value == PrintHostType::htFlashforge && !printer.opt_string("print_host").empty() ? &printer : nullptr;
}

// Takes a photo for a record. Calls done with an empty string if it worked.
void take_record_photo(const std::string &id, std::function<void(const std::string &)> done)
{
    const DynamicPrintConfig *printer = flashforge_printer();
    if (printer == nullptr) {
        done("Taking a photo only works with a Flashforge printer connected. You can add your own photo instead.");
        return;
    }
    capture_flashforge_photo(printer->opt_string("print_host"), [id, done](bool ok, const std::string &jpeg, const std::string &error) {
        json record = find_record(id);
        if (!ok || record.is_null()) {
            done(ok ? "This print is no longer in the journal." : "No photo: " + error + ".");
            return;
        }
        const wxMemoryBuffer bytes = wxBase64Decode(jpeg.data(), jpeg.size());
        const std::string name = new_photo_name(record, "camera");
        boost::nowide::ofstream((boost::filesystem::path(journal_folder()) / name).string(), std::ios::binary)
            .write(static_cast<const char *>(bytes.GetData()), bytes.GetDataLen());
        // A new camera shot replaces the last one, and stays first in line.
        json photos = json::array({name});
        for (const std::string &old : record["photos"].get<std::vector<std::string>>()) {
            if (is_camera_photo(old))
                boost::filesystem::remove(boost::filesystem::path(journal_folder()) / old);
            else
                photos.push_back(old);
        }
        record["photos"] = photos;
        PrintJournal::save(journal_folder(), record);
        done("");
    });
}

json tool_definitions()
{
    const auto string_type = json{{"type", "string"}};
    const auto list_of = [](const json &item) { return json{{"type", "array"}, {"items", item}}; };
    const auto object_of = [](const json &properties) {
        json required = json::array();
        for (const auto &property : properties.items())
            required.push_back(property.key());
        return json{{"type", "object"}, {"additionalProperties", false}, {"required", required}, {"properties", properties}};
    };

    json properties = {{"summary", string_type},
                       {"fixed", list_of(object_of({{"key", {{"type", "string"}, {"enum", AISetup::keys_outside_bars()}}},
                                                    {"value", string_type},
                                                    {"reason", string_type}}))}};
    for (const AISetup::Bar &bar : AISetup::bars()) {
        const json level = object_of({{"label", string_type},
                                      {"changes", list_of(object_of({{"key", {{"type", "string"}, {"enum", bar.keys}}}, {"value", string_type}}))}});
        properties[bar.id] = object_of({{"recommended", {{"type", "integer"}}}, {"levels", list_of(level)}});
    }
    return json::array({{{"name", "propose_settings"},
                         {"description", "Give the settings for this print, including every position of every bar."},
                         {"strict", true},
                         {"input_schema", object_of(properties)}}});
}

const char *const SYSTEM_PROMPT =
    "You set up 3D prints for someone who cares about the result but does not want to learn slicer settings. "
    "You get one request, so don't ask questions: call propose_settings right away. You are given what the user chose, the printer, "
    "each print head with the filament on it, the current settings, the valid choices for list settings, and measurements of the model.\n\n"
    "The user then moves four bars themselves without coming back to you, so you decide every position now. "
    "For each bar give 3 levels in order from its left end to its right end, and set recommended to the 0-based level that suits this print:\n"
    "- quality: from faster to better surface.\n"
    "- strength: from lighter to stronger.\n"
    "- supports: from easiest to remove to cleanest underside, judged for the materials in use. Give no levels if this print will have no supports.\n"
    "- seam: from quickest to most hidden.\n"
    "Every level of a bar lists the same settings, each with its value at that level, including any that stay equal to the current value. "
    "A level's label says in a few plain words what the user gets. "
    "Put everything that doesn't depend on a bar in fixed, listing only values that differ from the current ones, with a one-sentence reason a beginner understands. "
    "Use the summary to say what you decided and anything the user should watch for.\n\n"
    "Rules for the settings:\n"
    "- Values use the slicer's own format, for example \"0.2\", \"3\", \"15%\", \"gyroid\", \"1\" for on and \"0\" for off, and speeds in mm/s. "
    "Settings listed in setting_choices take one of those values.\n"
    "- user_choices are decided and the app applies them whatever you say. Plan everything else around them, and warn in the summary if one carries a risk.\n"
    "- parts_starting_in_mid_air above 0 means the model can't print this way up without supports. overhang_percent_of_surface shows how much else may need them.\n"
    "- support_filament and support_interface_filament take a head number, and 0 means the part's own filament. Only use a head with filament on it. "
    "When you are the one choosing, prefer a material whose bed temperature is close to the part's.\n"
    "- A different material on the support interface needs support_interface_top_layers above 0. One that doesn't bond to the part can use a support_top_z_distance of 0. "
    "The part's own material needs a gap to come off.\n"
    "- Printing with more than one head may need enable_prime_tower. Say so in its reason if you change it.\n"
    "- past_prints lists how earlier prints on this printer turned out. Avoid what went wrong there, and if a change didn't help, don't repeat it. Mention it in the summary when a past print changed your choice.\n"
    "If the user then asks for changes, what they ask for comes first: call propose_settings again in full, with their request in it even if you would choose differently, "
    "and put any concern in the summary.";

class AISetupDialog : public WebPageDialog
{
public:
    AISetupDialog() : WebPageDialog(_L("AI Setup"), "ai_setup.html", wxSize(680, 760)), m_alive(std::make_shared<bool>(true)) {}
    ~AISetupDialog() override { *m_alive = false; }

protected:
    void on_message(const std::string &cmd, const json &data) override
    {
        const auto alive = std::weak_ptr<bool>(m_alive);
        if (AI::handle_settings_message("setup", cmd, data, [this, alive](const json &message) {
                if (!alive.expired())
                    send(message);
            }))
            return;
        if (cmd == "ready") {
            send(AI::settings_message("setup"));
            send({{"type", "init"},
                  {"has_key", AI::usable("setup")},
                  {"has_model", !wxGetApp().plater()->model().objects.empty()},
                  {"heads", head_facts()},
                  {"objects", m_objects = model_facts()}});
            read_loaded_filaments([this, alive = std::weak_ptr<bool>(m_alive)](const std::vector<LoadedFilament> &loaded) {
                if (alive.expired())
                    return;
                m_loaded = loaded;
                send({{"type", "heads"}, {"heads", head_facts()}});
            });
        } else if (cmd == "start") {
            start(data);
        } else if (cmd == "answer") {
            answer(data.at("text").get<std::string>());
        } else if (cmd == "apply") {
            apply(data.at("levels"));
        } else if (cmd == "undo") {
            undo();
        }
    }

private:
    void start(const json &form)
    {
        m_messages   = json::array();
        m_pending_id.clear();
        m_cost       = 0.;

        // The app applies these itself, so they hold whatever Claude replies.
        m_chosen.clear();
        const std::string support = form.value("support", "auto"), style = form.value("style", "auto");
        if (support != "auto")
            m_chosen.emplace_back("enable_support", support == "on" ? "1" : "0");
        if (support != "off") {
            if (style != "auto")
                m_chosen.emplace_back("support_type", style == "tree" ? "tree(auto)" : "normal(auto)");
            if (const int body = form.value("body", -1); body >= 0)
                m_chosen.emplace_back("support_filament", std::to_string(body));
            if (const int interface_body = form.value("interface", -1); interface_body >= 0)
                m_chosen.emplace_back("support_interface_filament", std::to_string(interface_body));
        }
        json chosen = json::object();
        for (const auto &[key, value] : m_chosen)
            chosen[key] = value;

        const PresetBundle &bundle = *wxGetApp().preset_bundle;
        const DynamicPrintConfig &print = bundle.prints.get_edited_preset().config;
        json current = json::object();
        for (const std::string &key : AISetup::allowed_keys())
            if (print.has(key))
                current[key] = print.opt_serialize(key);
        const DynamicPrintConfig &printer = bundle.printers.get_edited_preset().config;
        const auto *nozzle = printer.option<ConfigOptionFloats>("nozzle_diameter");

        json choices = json::object();
        for (const std::string &key : AISetup::allowed_keys())
            if (const ConfigOptionDef *def = print_config_def.get(key); def != nullptr && def->type == coEnum)
                choices[key] = def->enum_values;

        const json context = {{"printer", bundle.printers.get_edited_preset().name},
                              {"nozzle_mm", nozzle != nullptr ? nozzle->get_at(0) : 0.4},
                              {"print_heads", head_facts()},
                              {"setting_choices", choices},
                              {"print_profile", bundle.prints.get_edited_preset().name},
                              {"current_settings", current},
                              {"objects", m_objects},
                              {"past_prints", past_prints()},
                              {"user_choices", chosen},
                              {"what_it_is_for", form.value("purpose", "")},
                              {"user_notes", form.value("notes", "")}};
        m_messages.push_back({{"role", "user"}, {"content", "Set up this print.\n" + context.dump(1)}});
        request();
    }

    static json past_prints()
    {
        const DynamicPrintConfig full = wxGetApp().preset_bundle->full_config();
        return PrintJournal::lessons_for(PrintJournal::load_all(journal_folder()), current_printer(), current_materials(full), PrintJournal::settings_from(full),
                                         AISetup::allowed_keys());
    }

    const LoadedFilament *loaded_on(size_t head) const
    {
        for (const LoadedFilament &item : m_loaded)
            if (item.slot == int(head))
                return &item;
        return nullptr;
    }

    size_t head_count() const { return std::max(wxGetApp().preset_bundle->filament_presets.size(), m_loaded.size()); }

    // What's on each head: the printer's word if it answered, otherwise what the app has set up.
    json head_facts() const
    {
        PresetBundle &bundle  = *wxGetApp().preset_bundle;
        const auto   *colours = bundle.project_config.option<ConfigOptionStrings>("filament_colour");
        json          heads   = json::array();
        for (size_t head = 1; head <= head_count(); ++head) {
            const LoadedFilament *loaded = loaded_on(head);
            json fact = {{"head", head}};
            if (loaded != nullptr && !loaded->has_filament) {
                fact["empty"] = true;
                heads.push_back(fact);
                continue;
            }
            std::string name = loaded != nullptr ? loaded->preset : std::string();
            if (name.empty() && head <= bundle.filament_presets.size())
                name = bundle.filament_presets[head - 1];
            fact["filament"] = name;
            fact["colour"]   = loaded != nullptr ? loaded->colour : (colours != nullptr && head <= colours->values.size() ? colours->values[head - 1] : std::string());
            if (loaded != nullptr)
                fact["printer_calls_it"] = loaded->material;
            if (const Preset *preset = bundle.filaments.find_preset(name))
                for (const char *key : {"filament_type", "nozzle_temperature", "hot_plate_temp", "filament_soluble", "filament_is_support"})
                    if (preset->config.has(key))
                        fact[key] = preset->config.opt_serialize(key);
            heads.push_back(fact);
        }
        return heads;
    }

    void answer(const std::string &text)
    {
        if (m_pending_id.empty()) {
            m_messages.push_back({{"role", "user"}, {"content", text}});
        } else {
            json result = {{"type", "tool_result"}, {"tool_use_id", m_pending_id}, {"content", text}};
            m_messages.push_back({{"role", "user"}, {"content", json::array({result})}});
            m_pending_id.clear();
        }
        request();
    }

    void request()
    {
        AI::Request request;
        request.system   = SYSTEM_PROMPT;
        request.tools    = tool_definitions();
        request.effort   = "medium";
        request.messages = m_messages;
        send({{"type", "thinking"}});
        std::weak_ptr<bool> alive = m_alive;
        AI::chat(AI::choice("setup"), request, [this, alive](const AI::Reply &reply) {
            if (!alive.expired())
                on_reply(reply);
        });
    }

    void on_reply(const AI::Reply &reply)
    {
        if (!reply.ok) {
            send({{"type", "error"}, {"message", reply.error}, {"bad_key", reply.bad_key}});
            return;
        }
        if (reply.cost_known) {
            m_cost += reply.cost;
            send({{"type", "cost"}, {"dollars", m_cost}});
        }
        if (reply.stop == "refusal") {
            send({{"type", "error"}, {"message", "The AI declined this request. Try describing the print differently."}});
            return;
        }
        if (reply.stop == "max_tokens") {
            send({{"type", "error"}, {"message", "The reply was cut off. Please start again."}});
            return;
        }

        m_messages.push_back({{"role", "assistant"}, {"content", reply.content}});
        // The last conversation stays on this Mac, so a wrong result can be traced. The key isn't in it.
        boost::nowide::ofstream((boost::filesystem::path(data_dir()) / "ai_setup_last.json").string()) << m_messages.dump(1, ' ', false, json::error_handler_t::replace);

        std::string text;
        for (const json &block : reply.content) {
            const std::string type = block.value("type", "");
            if (type == "text") {
                text += block.value("text", "");
            } else if (type == "tool_use") {
                m_pending_id = block.value("id", "");
                proposal(block["input"]);
                return;
            }
        }
        send({{"type", "error"}, {"message", "The AI replied without settings: " + text}});
    }

    static bool is_head_setting(const std::string &key) { return key == "support_filament" || key == "support_interface_filament"; }

    // Checks one change and adds it to the list if it may be applied. Returns what to show for it.
    json checked_row(const std::string &key, const std::string &value, const std::string &reason, std::vector<std::pair<std::string, std::string>> &out)
    {
        const PresetBundle &bundle = *wxGetApp().preset_bundle;
        const DynamicPrintConfig &print   = bundle.prints.get_edited_preset().config;
        const DynamicPrintConfig &printer = bundle.printers.get_edited_preset().config;
        const auto *nozzle    = printer.option<ConfigOptionFloats>("nozzle_diameter");
        const auto *max_speed = printer.option<ConfigOptionFloats>("machine_max_speed_x");
        const AISetup::CheckedChange checked = AISetup::check_change(key, value, nozzle != nullptr ? nozzle->get_at(0) : 0.,
                                                                     max_speed != nullptr ? max_speed->get_at(0) : 0., int(head_count()));
        std::string note     = checked.note;
        bool        accepted = checked.accepted;
        if (accepted && is_head_setting(key)) {
            const LoadedFilament *loaded = loaded_on(size_t(std::atoi(checked.value.c_str())));
            if (loaded != nullptr && !loaded->has_filament) {
                accepted = false;
                note     = "The printer says this head has no filament.";
            }
        }
        if (accepted)
            out.emplace_back(key, checked.value);
        const ConfigOptionDef *def = print_config_def.get(key);
        return {{"label", def != nullptr ? def->label : key},
                {"before", print.has(key) ? print.opt_serialize(key) : ""},
                {"after", checked.value},
                {"accepted", accepted},
                {"reason", reason},
                {"note", note}};
    }

    void proposal(const json &input)
    {
        m_fixed.clear();
        m_levels.clear();

        json fixed = json::array();
        for (const auto &[key, value] : m_chosen)
            fixed.push_back(checked_row(key, value, "You chose this.", m_fixed));
        for (const json &change : input.value("fixed", json::array())) {
            const std::string key = change.value("key", "");
            const bool chosen = std::any_of(m_chosen.begin(), m_chosen.end(), [&key](const auto &item) { return item.first == key; });
            if (!chosen)
                fixed.push_back(checked_row(key, change.value("value", ""), change.value("reason", ""), m_fixed));
        }

        json bars = json::array();
        for (const AISetup::Bar &bar : AISetup::bars()) {
            const json &answer = input.contains(bar.id) ? input[bar.id] : json::object();
            json levels = json::array();
            for (const json &level : answer.value("levels", json::array())) {
                std::vector<std::pair<std::string, std::string>> changes;
                json rows = json::array();
                for (const json &change : level.value("changes", json::array()))
                    rows.push_back(checked_row(change.value("key", ""), change.value("value", ""), "", changes));
                m_levels[bar.id].push_back(std::move(changes));
                levels.push_back({{"label", level.value("label", "")}, {"rows", rows}});
            }
            if (!levels.empty())
                bars.push_back({{"id", bar.id},
                                {"title", bar.title},
                                {"left", bar.left},
                                {"right", bar.right},
                                {"recommended", std::clamp(answer.value("recommended", 0), 0, int(levels.size()) - 1)},
                                {"levels", levels}});
        }
        send({{"type", "proposal"}, {"summary", input.value("summary", "")}, {"fixed", fixed}, {"bars", bars}});
    }

    // positions: where each bar was left, by bar id.
    void apply(const json &positions)
    {
        m_changes = m_fixed;
        for (const auto &[id, levels] : m_levels)
            if (const size_t position = positions.value(id, size_t(0)); position < levels.size())
                m_changes.insert(m_changes.end(), levels[position].begin(), levels[position].end());

        Tab *tab = wxGetApp().get_tab(Preset::TYPE_PRINT);
        if (tab == nullptr || m_changes.empty()) {
            send({{"type", "error"}, {"message", "There are no settings to apply."}});
            return;
        }
        m_previous_preset = wxGetApp().preset_bundle->prints.get_selected_preset_name();

        // Support may use a head the app hasn't been told about yet.
        size_t head_needed = 0;
        for (const auto &[key, value] : m_changes)
            if (is_head_setting(key))
                head_needed = std::max(head_needed, size_t(std::atoi(value.c_str())));
        if (const size_t heads = wxGetApp().preset_bundle->filament_presets.size(); head_needed > heads) {
            for (size_t head = heads + 1; head <= head_needed; ++head)
                if (const LoadedFilament *loaded = loaded_on(head); loaded != nullptr && !loaded->preset.empty())
                    set_head_filament(head - 1, loaded->preset, loaded->colour);
            refresh_filaments();
        }

        const json dropped = load_print_changes(m_changes, "AI setup ");
        send({{"type", "applied"}, {"preset", wxGetApp().preset_bundle->prints.get_selected_preset_name()}, {"dropped", dropped}});
    }

    void undo()
    {
        Tab *tab = wxGetApp().get_tab(Preset::TYPE_PRINT);
        if (tab != nullptr && !m_previous_preset.empty())
            tab->select_preset(m_previous_preset);
        send({{"type", "undone"}, {"preset", m_previous_preset}});
    }

    std::shared_ptr<bool>                            m_alive;
    json                                             m_messages;
    std::string                                      m_pending_id;
    double                                           m_cost{0.};
    std::vector<std::pair<std::string, std::string>> m_changes;
    std::string                                      m_previous_preset;
    std::vector<LoadedFilament>                      m_loaded;
    json                                             m_objects;
    std::vector<std::pair<std::string, std::string>> m_chosen;
    std::vector<std::pair<std::string, std::string>> m_fixed;
    std::map<std::string, std::vector<std::vector<std::pair<std::string, std::string>>>> m_levels;
};

// ---------------------------------------------------------------------------
// Printer, print head and filament choice when a file opens
// ---------------------------------------------------------------------------

class OpenChooserDialog : public WebPageDialog
{
public:
    bool chosen() const { return m_chosen; }

    OpenChooserDialog() : WebPageDialog(_L("Set Up This Print"), "open_chooser.html", wxSize(560, 560)) {}
    ~OpenChooserDialog() override { *m_alive = false; }

protected:
    void on_message(const std::string &cmd, const json &data) override
    {
        if (cmd == "ready") {
            send_state();
            send_loaded();
        } else if (cmd == "select_printer") {
            if (Tab *tab = wxGetApp().get_tab(Preset::TYPE_PRINTER))
                tab->select_preset(data.at("name").get<std::string>());
            send_state();
        } else if (cmd == "apply") {
            apply(data.at("head").get<int>(), data.at("filaments").get<std::vector<std::string>>(), data.at("colours").get<std::vector<std::string>>());
            m_chosen = true;
            EndModal(wxID_OK);
        }
    }

private:
    void send_loaded()
    {
        read_loaded_filaments([this, alive = m_alive](const std::vector<LoadedFilament> &loaded) {
            if (!*alive)
                return;
            json slots = json::array();
            for (const LoadedFilament &item : loaded)
                slots.push_back({{"slot", item.slot}, {"has", item.has_filament}, {"material", item.material}, {"colour", item.colour}, {"preset", item.preset}});
            send({{"type", "loaded"}, {"slots", slots}});
        });
    }

    // How many filaments the loaded model is painted or assigned with.
    static int slots_used()
    {
        int used = 1;
        for (const ModelObject *object : wxGetApp().plater()->model().objects) {
            if (object->config.has("extruder"))
                used = std::max(used, object->config.extruder());
            for (const ModelVolume *volume : object->volumes) {
                if (volume->config.has("extruder"))
                    used = std::max(used, volume->config.extruder());
                for (int extruder : volume->get_extruders())
                    used = std::max(used, extruder);
            }
        }
        return used;
    }

    void send_state()
    {
        PresetBundle &bundle = *wxGetApp().preset_bundle;

        std::map<std::string, json> by_model;
        for (const Preset &preset : bundle.printers.get_presets()) {
            if (!preset.is_visible || preset.is_default || preset.printer_technology() != ptFFF)
                continue;
            std::string model = preset.config.opt_string("printer_model");
            if (model.empty())
                model = preset.name;
            std::string label = preset.config.opt_string("printer_variant");
            label = label.empty() ? preset.name : label + " mm";
            by_model[model].push_back({{"name", preset.name}, {"label", label}});
        }
        json printers = json::array();
        for (const auto &[model, variants] : by_model)
            printers.push_back({{"model", model}, {"variants", variants}});

        const Preset &printer = bundle.printers.get_edited_preset();
        std::string   model   = printer.config.opt_string("printer_model");
        if (model.empty())
            model = printer.name;
        const auto *nozzles = printer.config.option<ConfigOptionFloats>("nozzle_diameter");
        const int   heads   = nozzles != nullptr ? int(nozzles->size()) : 1;

        std::vector<std::pair<std::string, std::string>> names;
        for (const Preset &preset : bundle.filaments.get_presets()) {
            if (!preset.is_visible || !preset.is_compatible || preset.is_default)
                continue;
            names.emplace_back(preset.label(false), preset.name);
        }
        std::sort(names.begin(), names.end());
        json filaments = json::array();
        for (const auto &[label, name] : names)
            filaments.push_back({{"label", label}, {"value", name}});

        const int slots = slots_used();
        json      current = json::array();
        for (int slot = 0; slot < slots; ++slot) {
            const bool known = size_t(slot) < bundle.filament_presets.size();
            current.push_back(known ? bundle.filament_presets[slot] : bundle.filament_presets.front());
        }

        // What the app has set up for each head, until the printer says what's really loaded.
        const auto *colours   = bundle.project_config.option<ConfigOptionStrings>("filament_colour");
        json        head_info = json::array();
        for (size_t head = 0; head < size_t(heads); ++head) {
            const bool set = head < bundle.filament_presets.size();
            head_info.push_back({{"preset", set ? bundle.filament_presets[head] : std::string()},
                                 {"colour", set && colours != nullptr && head < colours->values.size() ? colours->values[head] : std::string()}});
        }

        send({{"type", "state"},
              {"printers", printers},
              {"model", model},
              {"printer", printer.name},
              {"heads", heads},
              {"slots", slots},
              {"head_info", head_info},
              {"filaments", filaments},
              {"current", current}});
    }

    void apply(int head, const std::vector<std::string> &filaments, const std::vector<std::string> &slot_colours)
    {
        Plater *plater = wxGetApp().plater();

        // One filament goes on the chosen head. Several keep their own slots, one per head.
        const size_t first = filaments.size() == 1 ? size_t(std::max(head, 1) - 1) : 0;
        for (size_t i = 0; i < filaments.size(); ++i)
            set_head_filament(first + i, filaments[i], i < slot_colours.size() ? slot_colours[i] : std::string());

        if (filaments.size() == 1) {
            for (ModelObject *object : plater->model().objects) {
                object->config.set_key_value("extruder", new ConfigOptionInt(head));
                for (ModelVolume *volume : object->volumes)
                    if (volume->config.has("extruder"))
                        volume->config.set_key_value("extruder", new ConfigOptionInt(head));
            }
            plater->sidebar().obj_list()->reload_all_plates();
        }

        refresh_filaments();
    }

    std::shared_ptr<bool> m_alive{std::make_shared<bool>(true)};
    bool                  m_chosen{false};
};

// ---------------------------------------------------------------------------
// Print journal
// ---------------------------------------------------------------------------

class JournalDialog : public WebPageDialog
{
public:
    static void open(const std::string &id = {}, const std::string &problem = {})
    {
        if (s_open == nullptr)
            s_open = new JournalDialog();
        s_open->m_show    = id;
        s_open->m_problem = problem;
        s_open->Show();
        s_open->Raise();
        if (s_open->m_ready)
            s_open->send_list();
    }

    // Something changed outside the window.
    static void refresh()
    {
        if (s_open != nullptr && s_open->m_ready)
            s_open->send_list();
    }

protected:
    void on_message(const std::string &cmd, const json &data) override
    {
        const std::string id = data.value("id", "");
        if (cmd == "ready") {
            m_ready = true;
            send_list();
        } else if (cmd == "open") {
            send_record(id);
        } else if (cmd == "review_now") {
            const Model &model = wxGetApp().plater()->model();
            const std::string name = model.objects.empty() ? std::string("Print") : model.objects.front()->name;
            json record = new_journal_record(name, name);
            record["status"] = "added by hand";
            record["state"]  = "done";
            PrintJournal::save(journal_folder(), record);
            m_show = record["id"].get<std::string>();
            send_list();
        } else if (cmd == "photo") {
            busy(id, "Taking a photo…");
            take_record_photo(id, [this, id, alive = std::weak_ptr<bool>(m_alive)](const std::string &problem) {
                if (!alive.expired())
                    finished(id, problem);
            });
        } else if (cmd == "add_photos") {
            add_photos(id);
        } else if (cmd == "remove_photo") {
            remove_photo(id, data.value("name", ""));
        } else if (cmd == "note") {
            json record = find_record(id);
            if (!record.is_null()) {
                record["note"] = data.value("text", "");
                PrintJournal::save(journal_folder(), record);
            }
        } else if (cmd == "analyse") {
            busy(id, "Claude is looking at the photo…");
            analyse_record(id, [this, id, alive = std::weak_ptr<bool>(m_alive)](const std::string &problem) {
                if (!alive.expired())
                    finished(id, problem);
            });
        } else if (cmd == "wrong") {
            json record = find_record(id);
            const size_t index = data.value("defect", size_t(0));
            if (!record.is_null() && record.contains("report") && index < record["report"]["defects"].size()) {
                record["report"]["defects"][index]["wrong"] = data.value("wrong", true);
                PrintJournal::save(journal_folder(), record);
                send_record(id);
            }
        } else if (cmd == "delete") {
            const json record = find_record(id);
            if (!record.is_null())
                PrintJournal::remove(journal_folder(), record);
            send_list();
        }
    }

private:
    JournalDialog() : WebPageDialog(_L("Print Journal"), "journal.html", wxSize(860, 720))
    {
        Bind(wxEVT_CLOSE_WINDOW, [](wxCloseEvent &) {
            JournalDialog *closing = s_open;
            s_open = nullptr;
            closing->Destroy();
        });
    }

    void busy(const std::string &id, const std::string &text) { send({{"type", "busy"}, {"id", id}, {"text", text}}); }

    void finished(const std::string &id, const std::string &problem)
    {
        // Last, as redrawing the list clears any message on the page.
        send_list();
        send_record(id);
        send({{"type", "done"}, {"id", id}, {"problem", problem}});
    }

    void send_list()
    {
        json rows = json::array();
        for (const json &record : PrintJournal::load_all(journal_folder()))
            rows.push_back({{"id", record.value("id", "")},
                            {"when", record.value("when", "")},
                            {"file", record.value("file", "")},
                            {"state", record.value("state", "")},
                            {"status", record.value("status", "")},
                            {"overall", record.contains("report") ? record["report"].value("overall", "") : std::string()}});
        send({{"type", "list"}, {"rows", rows}, {"show", m_show}, {"has_key", AI::usable("setup")}, {"problem", m_problem}});
        m_show.clear();
        m_problem.clear();
    }

    void send_record(const std::string &id)
    {
        json record = find_record(id);
        if (record.is_null())
            return;
        const PrintJournal::Settings current = PrintJournal::settings_from(wxGetApp().preset_bundle->full_config());
        const PrintJournal::Settings settings = record.value("settings", PrintJournal::Settings{});
        if (record.contains("report"))
            for (json &defect : record["report"]["defects"]) {
                json rows = json::array();
                for (const json &change : defect.value("changes", json::array()))
                    rows.push_back(describe_change(change.value("key", ""), change.value("value", ""), settings, nullptr));
                defect["rows"] = rows;
            }
        json images = json::array();
        for (const std::string &photo : record.value("photos", std::vector<std::string>{})) {
            boost::nowide::ifstream file((boost::filesystem::path(journal_folder()) / photo).string(), std::ios::binary);
            const std::string bytes((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
            images.push_back({{"name", photo},
                              {"camera", is_camera_photo(photo)},
                              {"source", "data:image/jpeg;base64," + wxBase64Encode(bytes.data(), bytes.size()).ToStdString()}});
        }
        record.erase("settings");
        record["images"]        = images;
        record["same_settings"] = settings == current;
        send({{"type", "record"}, {"record", record}});
    }

    void add_photos(const std::string &id)
    {
        json record = find_record(id);
        if (record.is_null())
            return;
        wxFileDialog dialog(this, _L("Choose photos of this print"), wxEmptyString, wxEmptyString, "Photos (*.jpg;*.jpeg;*.heic;*.png)|*.jpg;*.jpeg;*.heic;*.png",
                            wxFD_OPEN | wxFD_FILE_MUST_EXIST | wxFD_MULTIPLE);
        if (dialog.ShowModal() != wxID_OK)
            return;
        wxArrayString chosen;
        dialog.GetPaths(chosen);

        std::string problem;
        for (const wxString &path : chosen) {
            const std::vector<std::string> photos = record["photos"].get<std::vector<std::string>>();
            const size_t own = std::count_if(photos.begin(), photos.end(), [](const std::string &photo) { return !is_camera_photo(photo); });
            if (own >= MAX_OWN_PHOTOS) {
                problem = "Only 3 photos of your own fit, so the rest weren't added.";
                break;
            }
            const std::string name = new_photo_name(record, "own");
            if (import_photo(path, boost::filesystem::path(journal_folder()) / name))
                record["photos"].push_back(name);
            else
                problem = "Couldn't read " + into_u8(wxFileName(path).GetFullName()) + ".";
        }
        PrintJournal::save(journal_folder(), record);
        finished(id, problem);
    }

    void remove_photo(const std::string &id, const std::string &name)
    {
        json record = find_record(id);
        if (record.is_null())
            return;
        json kept = json::array();
        for (const std::string &photo : record["photos"].get<std::vector<std::string>>()) {
            if (photo == name)
                boost::filesystem::remove(boost::filesystem::path(journal_folder()) / photo);
            else
                kept.push_back(photo);
        }
        record["photos"] = kept;
        PrintJournal::save(journal_folder(), record);
        send_record(id);
    }

    static inline JournalDialog *s_open{nullptr};
    std::shared_ptr<bool>        m_alive{std::make_shared<bool>(true)};
    bool                         m_ready{false};
    std::string                  m_show;
    std::string                  m_problem;
};

// Follows the print the app last sent, and when it ends takes a photo and has it read.
// Says the printer needs attention, without blocking the app. Only the latest one stays open.
class PrinterAlertDialog : public WebPageDialog
{
public:
    static void show(const json &alert)
    {
        if (s_open != nullptr)
            s_open->Destroy();
        s_open = new PrinterAlertDialog(alert);
        s_open->Show();
        s_open->Raise();
        wxGetApp().mainframe->RequestUserAttention(wxUSER_ATTENTION_ERROR);
        wxBell();
    }

    ~PrinterAlertDialog() override
    {
        // Destroying is deferred, so a newer alert may be showing by now.
        if (s_open == this)
            s_open = nullptr;
    }

protected:
    void on_message(const std::string &cmd, const json &) override
    {
        if (cmd == "ready")
            send(m_alert);
        else if (cmd == "device") {
            wxGetApp().mainframe->request_select_tab(TAB_ID_MONITOR);
            wxGetApp().mainframe->Raise();
            Close();
        }
    }

private:
    explicit PrinterAlertDialog(const json &alert) : WebPageDialog(_L("Printer needs attention"), "printer_alert.html", wxSize(460, 300)), m_alert(alert)
    {
        Bind(wxEVT_CLOSE_WINDOW, [this](wxCloseEvent &) { Destroy(); });
    }

    static inline PrinterAlertDialog *s_open{nullptr};
    json                              m_alert;
};

class JournalWatcher
{
public:
    static JournalWatcher &get()
    {
        static auto *watcher = new JournalWatcher(); // never destroyed, as its timer must not outlive wx
        return *watcher;
    }

    void wake()
    {
        if (!m_timer.IsRunning() && !active().is_null())
            m_timer.Start(POLL_MS);
    }

    // A pause the user asked for from this app isn't news to them.
    void expect_pause() { m_expected_pause_until = std::time(nullptr) + EXPECTED_PAUSE_SECONDS; }

private:
    static constexpr int POLL_MS = 15000;
    static constexpr int EXPECTED_PAUSE_SECONDS = 5 * 60;
    static constexpr int NEVER_STARTED_SECONDS = 30 * 60;

    JournalWatcher()
    {
        m_timer.Bind(wxEVT_TIMER, [this](wxTimerEvent &) { poll(); });
    }

    static json active()
    {
        for (json &record : PrintJournal::load_all(journal_folder()))
            if (record.value("state", "") == "waiting" || record.value("state", "") == "printing")
                return std::move(record);
        return nullptr;
    }

    void check_alert(const std::string &kind, const std::string &status, const std::string &error_code, const json &detail, const json &record)
    {
        const std::string key = kind + error_code;
        if (key == m_alerted)
            return;
        m_alerted = key;
        if (kind.empty())
            return;
        if (kind == "paused" && std::time(nullptr) < m_expected_pause_until) {
            m_expected_pause_until = 0;
            return;
        }
        const std::string file = detail.value("printFileName", "");
        BOOST_LOG_TRIVIAL(warning) << "Printer alert: " << kind << ", status " << status << ", code " << error_code;
        PrinterAlertDialog::show({{"kind", kind},
                                  {"code", error_code},
                                  {"file", file.empty() ? record.value("file", "") : file},
                                  {"layer", detail.value("printLayer", 0)},
                                  {"layers", detail.value("targetPrintLayer", 0)}});
    }

    void poll()
    {
        const json record = active();
        if (record.is_null()) {
            m_timer.Stop();
            return;
        }
        const DynamicPrintConfig *printer = flashforge_printer();
        if (printer == nullptr || m_busy)
            return;
        m_busy = true;
        read_flashforge_details(printer->opt_string("print_host"), printer->opt_string("flashforge_serial_number"), printer->opt_string("printhost_apikey"),
                                [this](bool ok, const std::string &body, const std::string &) {
                                    m_busy = false;
                                    if (ok)
                                        on_details(body);
                                });
    }

    void on_details(const std::string &body)
    {
        json record = active();
        const json parsed = json::parse(body, nullptr, false);
        if (record.is_null() || !parsed.is_object())
            return;
        const json       &detail = parsed.contains("detail") ? parsed["detail"] : parsed;
        std::string       status = detail.value("status", "");
        std::transform(status.begin(), status.end(), status.begin(), [](unsigned char c) { return char(std::tolower(c)); });
        const std::string file = detail.value("printFileName", "");
        const std::string error_code = detail.value("errorCode", "");
        check_alert(PrintJournal::alert_kind(status, error_code), status, error_code, detail, record);

        if (record.value("state", "") == "waiting") {
            if (PrintJournal::still_going(status)) {
                // The printer's name for the file is the one to follow.
                record["state"] = "printing";
                record["file"]  = file.empty() ? record.value("file", "") : file;
                PrintJournal::save(journal_folder(), record);
            } else if (std::int64_t(std::time(nullptr)) - record.value("created", std::int64_t(0)) > NEVER_STARTED_SECONDS) {
                PrintJournal::remove(journal_folder(), record); // the upload must have failed
            }
            return;
        }

        if (file == record.value("file", "") && PrintJournal::still_going(status)) {
            if (detail.value("printLayer", 0) != record.value("layer", 0)) {
                record["layer"]  = detail.value("printLayer", 0);
                record["layers"] = detail.value("targetPrintLayer", 0);
                PrintJournal::save(journal_folder(), record);
            }
            return;
        }

        // It ended. Only the end state of this same file means the part is what the camera sees.
        const bool on_bed = file == record.value("file", "") && (status == "completed" || status == "cancel" || status == "error");
        record["state"]  = "done";
        record["status"] = status;
        if (!error_code.empty())
            record["error_code"] = error_code;
        PrintJournal::save(journal_folder(), record);
        JournalDialog::refresh();
        if (!on_bed) {
            JournalDialog::open(record.value("id", ""));
            return;
        }
        const std::string id = record.value("id", "");
        const bool failed = status == "error";
        // The head needs time to move off the part before the picture.
        auto *pause = new wxTimer();
        pause->Bind(wxEVT_TIMER, [pause, id, failed](wxTimerEvent &) {
            pause->Stop();
            wxGetApp().CallAfter([pause] { delete pause; });
            // Claude reads it once the user has had their say, so that one paid request sees everything.
            // After an error the alert is what the user needs, and the journal keeps the photo for later.
            take_record_photo(id, [id, failed](const std::string &problem) {
                if (failed)
                    JournalDialog::refresh();
                else
                    JournalDialog::open(id, problem);
            });
        });
        pause->StartOnce(30000);
    }

    wxTimer     m_timer;
    bool        m_busy{false};
    std::string m_alerted;
    std::time_t m_expected_pause_until{0};
};

// ---------------------------------------------------------------------------
// What past prints say, before sending this one
// ---------------------------------------------------------------------------

class BeforePrintDialog : public WebPageDialog
{
public:
    BeforePrintDialog(const json &tips, const PrintJournal::Settings &current)
        : WebPageDialog(_L("Before You Print"), "before_print.html", wxSize(640, 640)), m_tips(tips), m_current(current) {}

    bool go_ahead() const { return m_go_ahead; }

protected:
    void on_message(const std::string &cmd, const json &data) override
    {
        if (cmd == "ready") {
            json tips = m_tips;
            for (json &tip : tips) {
                json rows = json::array();
                for (const json &change : tip.value("changes", json::array()))
                    rows.push_back(describe_change(change.value("key", ""), change.value("value", ""), m_current, nullptr));
                tip["rows"] = rows;
            }
            send({{"type", "tips"}, {"tips", tips}});
        } else if (cmd == "print") {
            m_go_ahead = true;
            EndModal(wxID_OK);
        } else if (cmd == "apply") {
            std::vector<std::pair<std::string, std::string>> changes;
            for (const size_t index : data.at("tips").get<std::vector<size_t>>())
                if (index < m_tips.size())
                    for (const json &change : m_tips[index].value("changes", json::array()))
                        describe_change(change.value("key", ""), change.value("value", ""), m_current, &changes);
            if (!changes.empty())
                load_print_changes(changes, "After journal ");
            EndModal(wxID_OK);
        }
    }

private:
    json                   m_tips;
    PrintJournal::Settings m_current;
    bool                   m_go_ahead{false};
};

} // namespace

void show_print_journal()
{
    JournalDialog::open();
}

void start_print_journal()
{
    JournalWatcher::get().wake();
}

void journal_expect_pause()
{
    JournalWatcher::get().expect_pause();
}

void journal_print_sent(const std::string &file, const std::string &model_name)
{
    if (flashforge_printer() == nullptr)
        return;
    // Only one print runs at a time, so an older one still marked as running is over.
    for (json &old : PrintJournal::load_all(journal_folder()))
        if (old.value("state", "") == "waiting" || old.value("state", "") == "printing") {
            old["state"]  = "done";
            old["status"] = "unknown";
            PrintJournal::save(journal_folder(), old);
        }
    json record = new_journal_record(file, model_name);
    record["state"] = "waiting";
    PrintJournal::save(journal_folder(), record);
    JournalWatcher::get().wake();
}

bool journal_check_before_print()
{
    if (unattended_send() != nullptr)
        return true; // tips from past prints are for someone at the Mac
    const DynamicPrintConfig full = wxGetApp().preset_bundle->full_config();
    const PrintJournal::Settings current = PrintJournal::settings_from(full);
    const json tips = PrintJournal::tips_for(PrintJournal::load_all(journal_folder()), current_printer(), current_materials(full), current);
    if (tips.empty())
        return true;
    BeforePrintDialog dialog(tips, current);
    dialog.ShowModal();
    return dialog.go_ahead();
}

namespace {

// The printer's state in lower case, such as "ready" or "completed", or empty if it didn't answer.
std::string flashforge_status(const DynamicPrintConfig &printer)
{
    std::string body, error;
    if (!read_flashforge_details_sync(printer.opt_string("print_host"), printer.opt_string("flashforge_serial_number"),
                                      printer.opt_string("printhost_apikey"), body, error))
        return {};
    const json parsed = json::parse(body, nullptr, false);
    if (!parsed.is_object())
        return {};
    const json &detail = parsed.contains("detail") ? parsed["detail"] : parsed;
    std::string status = detail.value("status", "");
    std::transform(status.begin(), status.end(), status.begin(), [](unsigned char c) { return char(std::tolower(c)); });
    return status;
}

} // namespace

UnattendedSend *&unattended_send()
{
    static UnattendedSend *current = nullptr;
    return current;
}

bool printer_ready_check_before_print()
{
    const DynamicPrintConfig *printer = flashforge_printer();
    if (printer == nullptr)
        return true;
    std::string status;
    {
        wxBusyCursor busy;
        status = flashforge_status(*printer);
    }
    // After a print ends or is stopped, the printer waits to be told the bed is clear before it takes another.
    // Any other trouble, such as no answer, is left to the upload to report.
    if (status != "completed" && status != "cancel")
        return true;
    if (UnattendedSend *phone = unattended_send()) {
        if (!phone->bed_clear) {
            phone->error = "bed_not_clear"; // the phone asks, then sends again
            return false;
        }
    } else {
        MessageDialog ask(wxGetApp().mainframe,
                          _L("The printer is still showing the last print as finished, and it won't start a new one until it is told the bed is clear.") +
                              "\n\n" + _L("Is the bed empty and ready for a new print?"),
                          _L("Is the bed clear?"), wxYES_NO | wxICON_QUESTION);
        ask.SetButtonLabel(wxID_YES, _L("Yes, clear it and print"), true);
        ask.SetButtonLabel(wxID_NO, _L("Not yet"));
        if (ask.ShowModal() != wxID_YES)
            return false;
    }

    wxBusyCursor busy;
    std::string  body, error;
    send_flashforge_control_sync(printer->opt_string("print_host"), printer->opt_string("flashforge_serial_number"),
                                 printer->opt_string("printhost_apikey"), "stateCtrl_cmd", json{{"action", "setClearPlatform"}}, body, error);
    // It may say Success without acting, so go by what it reports next.
    for (int i = 0; i < 10; ++i) {
        if (flashforge_status(*printer) == "ready")
            return true;
        wxMilliSleep(1000);
    }
    if (UnattendedSend *phone = unattended_send()) {
        phone->error = _u8L("The printer didn't change to ready, so nothing was sent. Mark the bed clear on the printer's screen, then print again.");
        return false;
    }
    MessageDialog failed(wxGetApp().mainframe,
                         _L("The printer didn't change to ready, so nothing was sent. Mark the bed clear on the printer's screen, then print again."),
                         _L("Is the bed clear?"), wxOK | wxICON_WARNING);
    failed.ShowModal();
    return false;
}

bool support_check_before_print()
{
    if (unattended_send() != nullptr)
        return true; // a warning only; the phone already confirmed the send
    Print &print = wxGetApp().plater()->get_partplate_list().get_current_fff_print();
    wxString names;
    for (const PrintObject *object : print.objects()) {
        if (object->has_support())
            continue;
        for (const PrintStateBase::Warning &warning : object->step_state_with_warnings(posSupportMaterial).warnings)
            if (warning.message_id == PrintStateBase::SlicingNeedSupportOn) {
                names += "\n" + from_u8(object->model_object()->name);
                break;
            }
    }
    if (names.empty())
        return true;

    MessageDialog dialog(wxGetApp().mainframe,
                         _L("Support is off, but these have overhangs or floating parts that may sag or fail without it:") + "\n" + names,
                         _L("Overhangs without support"), wxYES_NO | wxCANCEL | wxICON_WARNING);
    dialog.SetButtonLabel(wxID_YES, _L("Turn on support"), true);
    dialog.SetButtonLabel(wxID_NO, _L("Print anyway"));
    const int answer = dialog.ShowModal();
    if (answer == wxID_YES) {
        if (Tab *tab = wxGetApp().get_tab(Preset::TYPE_PRINT)) {
            DynamicPrintConfig support;
            support.set_key_value("enable_support", new ConfigOptionBool(true));
            tab->load_config(support);
        }
        // Not sent: the plate slices again with support, for a look before sending.
        return false;
    }
    return answer == wxID_NO;
}

// ---------------------------------------------------------------------------
// Palettes and gradients
// ---------------------------------------------------------------------------

namespace {

struct PhysicalFilament
{
    std::string colour, name, type;
};

std::vector<PhysicalFilament> physical_filaments()
{
    std::vector<std::string> colours, names, types;
    wxGetApp().plater()->sidebar().collect_physical_filament_info(colours, names, types);
    std::vector<PhysicalFilament> filaments;
    for (size_t i = 0; i < colours.size(); ++i)
        filaments.push_back({colours[i], i < names.size() ? names[i] : "", i < types.size() ? types[i] : ""});
    return filaments;
}

json filaments_json(const std::vector<PhysicalFilament> &filaments)
{
    json list = json::array();
    for (size_t i = 0; i < filaments.size(); ++i)
        list.push_back({{"index", i + 1}, {"colour", filaments[i].colour}, {"name", filaments[i].name}, {"type", filaments[i].type}});
    return list;
}

// Room for this many more filament slots.
size_t free_slots()
{
    const size_t used = wxGetApp().preset_bundle->filament_presets.size();
    return used < size_t(EnforcerBlockerType::ExtruderMax) ? size_t(EnforcerBlockerType::ExtruderMax) - used : 0;
}

// Both filaments exist and are different, of the same material.
bool can_mix(const std::vector<PhysicalFilament> &filaments, size_t a, size_t b)
{
    return a >= 1 && b >= 1 && a <= filaments.size() && b <= filaments.size() && a != b && filaments[a - 1].type == filaments[b - 1].type;
}

// Slots for the mixes, added where the blend doesn't exist yet. 0-based, or -1 where there was no room.
std::vector<int> ensure_mixes(size_t a, size_t b, const std::vector<int> &ratios)
{
    std::vector<int> slots;
    for (const int ratio : ratios)
        slots.push_back(wxGetApp().plater()->sidebar().ensure_mixed_filament({unsigned(a), unsigned(b)}, {100 - ratio, ratio}));
    return slots;
}

size_t missing_mixes(size_t a, size_t b, const std::vector<int> &ratios)
{
    size_t missing = 0;
    for (const int ratio : ratios)
        if (find_fixed_mixed_filament(wxGetApp().preset_bundle->project_config, {unsigned(a), unsigned(b)}, {100 - ratio, ratio}) < 0)
            ++missing;
    return missing;
}

const size_t MAX_PALETTE_MIXES = 8;

class PaletteDialog : public WebPageDialog
{
public:
    PaletteDialog() : WebPageDialog(_L("Create a Palette"), "palette.html", wxSize(620, 420)), m_filaments(physical_filaments()) {}

protected:
    void on_message(const std::string &cmd, const json &data) override
    {
        if (cmd == "ready")
            send({{"type", "filaments"}, {"filaments", filaments_json(m_filaments)}});
        else if (cmd == "preview" || cmd == "create") {
            const size_t a = data.value("a", 0), b = data.value("b", 0);
            if (!can_mix(m_filaments, a, b))
                return;
            const std::vector<int> ratios  = palette_ratios(m_filaments[a - 1].colour, m_filaments[b - 1].colour, MAX_PALETTE_MIXES);
            const size_t           missing = missing_mixes(a, b, ratios);
            if (cmd == "create") {
                if (missing <= free_slots())
                    ensure_mixes(a, b, ratios);
                EndModal(wxID_OK);
                return;
            }
            json mixes = json::array();
            for (const int ratio : ratios)
                mixes.push_back({{"ratio", ratio}, {"colour", blend_color(m_filaments[a - 1].colour, m_filaments[b - 1].colour, ratio / 100.f)}});
            send({{"type", "preview"}, {"mixes", missing <= free_slots() ? mixes : json::array()}, {"existing", ratios.size() - missing},
                  {"room", missing <= free_slots() ? 1 : 0}});
        }
    }

private:
    std::vector<PhysicalFilament> m_filaments;
};

// Keyed by the object's id, so it follows the object when others are deleted.
std::map<size_t, ObjectGradient> &gradients()
{
    static std::map<size_t, ObjectGradient> painted;
    return painted;
}

void after_painting(int object_idx)
{
    Plater *plater = wxGetApp().plater();
    wxGetApp().obj_list()->update_info_items(object_idx);
    plater->get_partplate_list().notify_instance_update(object_idx, 0);
    plater->update();
    plater->get_current_canvas3D()->set_as_dirty();
}

class GradientDialog : public WebPageDialog
{
public:
    explicit GradientDialog(int object_idx)
        : WebPageDialog(_L("Colour Gradient"), "gradient.html", wxSize(640, 600)), m_object_idx(object_idx), m_filaments(physical_filaments())
    {}
    ~GradientDialog() override { wxGetApp().plater()->canvas3D()->hide_gradient_arrow(); }

protected:
    void on_message(const std::string &cmd, const json &data) override
    {
        ModelObject *object = wxGetApp().plater()->model().objects[m_object_idx];
        if (cmd == "ready") {
            send({{"type", "filaments"}, {"filaments", filaments_json(m_filaments)}, {"object", object->name}});
            return;
        }
        if (cmd != "preview" && cmd != "apply")
            return;
        const size_t a = data.value("a", 0), b = data.value("b", 0);
        if (!can_mix(m_filaments, a, b))
            return;
        const double      angle    = Geometry::deg2rad(data.value("angle", 0.));
        const std::string vertical = data.value("vertical", "");
        const Vec3d direction = vertical == "up" ? Vec3d::UnitZ() : vertical == "down" ? -Vec3d::UnitZ() : Vec3d(std::cos(angle), std::sin(angle), 0.);
        // One gradient mix of the two, aimed across the object; it runs from 90% of the first to 90% of the second.
        bool exists = false;
        for (const GradientDirection::Slot &slot : GradientDirection::gradient_slots(wxGetApp().preset_bundle->project_config))
            exists |= slot.first == a && slot.second == b && GradientDirection::first_share(slot, 0.) >= 0.5;

        if (cmd == "preview") {
            json colours = json::array();
            for (int step = 0; step <= 12; ++step)
                colours.push_back(blend_color(m_filaments[a - 1].colour, m_filaments[b - 1].colour, float(0.1 + 0.8 * step / 12.)));
            send({{"type", "preview"}, {"colours", exists || free_slots() > 0 ? colours : json::array()}, {"new_mix", !exists}});
            wxGetApp().plater()->canvas3D()->show_gradient_arrow(m_object_idx, direction, m_filaments[a - 1].colour, m_filaments[b - 1].colour);
            return;
        }

        Plater::TakeSnapshot snapshot(wxGetApp().plater(), _u8L("Paint colour gradient"));
        const int slot = wxGetApp().plater()->sidebar().ensure_gradient_mixed_filament(unsigned(a), unsigned(b));
        if (slot < 0)
            return;
        // The whole object prints with the mix, so earlier painting goes.
        for (ModelVolume *volume : object->volumes)
            if (volume->is_model_part())
                volume->mmu_segmentation_facets.reset();
        gradients().erase(object->id().id);
        wxGetApp().obj_list()->set_extruder_for_selected_items(slot + 1);
        object->config.set_key_value(GradientDirection::KEY, new ConfigOptionFloats({direction.x(), direction.y(), direction.z()}));
        after_painting(m_object_idx);
        EndModal(wxID_OK);
    }

private:
    int                           m_object_idx;
    std::vector<PhysicalFilament> m_filaments;
};

// Paints the object with a pattern as it is chosen, so it shows on the object behind the dialog. Cancel puts back
// the paint it had.
class PatternDialog : public WebPageDialog
{
public:
    explicit PatternDialog(int object_idx)
        : WebPageDialog(_L("Paint a Pattern"), "pattern.html", wxSize(860, 720)), m_object_idx(object_idx), m_filaments(physical_filaments())
    {
        for (const ModelVolume *volume : object()->volumes)
            m_before.push_back(volume->mmu_segmentation_facets.get_data());
    }
    bool applied() const { return m_applied; }
    void restore()
    {
        ModelObject *obj = object();
        for (size_t i = 0; i < obj->volumes.size() && i < m_before.size(); ++i) {
            TriangleSelector::TriangleSplittingData data = m_before[i];
            obj->volumes[i]->mmu_segmentation_facets.set_data(std::move(data));
        }
        after_painting(m_object_idx);
    }

protected:
    void on_message(const std::string &cmd, const json &data) override
    {
        const std::vector<PatternPaint::Pattern> &list = PatternPaint::patterns();
        if (cmd == "ready") {
            const int swatch_size = 40;
            json      patterns = json::array(), swatches = json::array();
            for (int i = 0; i < int(list.size()); ++i) {
                patterns.push_back({{"id", list[i].id}, {"name", list[i].name}, {"group", list[i].group}, {"colours", list[i].colours}});
                swatches.push_back(indices(PatternPaint::swatch(i, 8., 3, swatch_size, swatch_size, 40.)));
            }
            const Vec3d size = object()->instance_bounding_box(0).size();
            send({{"type", "start"}, {"patterns", patterns}, {"swatches", swatches}, {"swatch_size", swatch_size},
                  {"filaments", filaments_json(m_filaments)}, {"object", object()->name},
                  {"size", std::clamp(std::round(size.maxCoeff() / 6.), 3., 30.)}});
        } else if (cmd == "swatch") {
            const int pattern = data.value("pattern", -1);
            const double size = data.value("size", 10.);
            // The big swatch shows 60 mm, or more for a big pattern.
            send({{"type", "swatch"}, {"pattern", pattern},
                  {"indices", indices(PatternPaint::swatch(pattern, size, data.value("seed", 1u), 120, 120, std::max(60., size * 6.)))}});
        } else if (cmd == "preview" || cmd == "apply") {
            PatternPaint::Settings settings;
            settings.pattern = data.value("pattern", -1);
            settings.size    = std::clamp(data.value("size", 10.), 1., 200.);
            settings.seed    = data.value("seed", 1u);
            for (const json &f : data.value("filaments", json::array()))
                if (f.is_number_unsigned() && f.get<unsigned>() >= 1 && f.get<unsigned>() <= m_filaments.size())
                    settings.filaments.push_back(f.get<unsigned>());
            if (settings.pattern < 0 || settings.pattern >= int(list.size()) || settings.filaments.size() != list[settings.pattern].colours.size())
                return;
            wxBusyCursor busy;
            if (cmd == "preview") {
                // Coarser while choosing, so it keeps up.
                settings.detail = 0.8;
                settings.budget = 600000;
                const double detail = PatternPaint::paint(*object(), settings);
                after_painting(m_object_idx);
                send({{"type", "painted"}, {"detail", detail}});
                return;
            }
            settings.detail = std::clamp(data.value("detail", 0.5), 0.2, 2.);
            // Back to how it was, so undo goes back there.
            restore();
            Plater::TakeSnapshot snapshot(wxGetApp().plater(), _u8L("Paint a pattern"));
            gradients().erase(object()->id().id);
            PatternPaint::paint(*object(), settings);
            after_painting(m_object_idx);
            m_applied = true;
            EndModal(wxID_OK);
        } else if (cmd == "cancel")
            EndModal(wxID_CANCEL);
    }

private:
    ModelObject *object() const { return wxGetApp().plater()->model().objects[m_object_idx]; }
    static std::string indices(const std::vector<uint8_t> &values)
    {
        std::string text(values.size(), '0');
        for (size_t i = 0; i < values.size(); ++i)
            text[i] = char('0' + std::min<int>(values[i], 9));
        return text;
    }

    int                                                  m_object_idx;
    std::vector<PhysicalFilament>                        m_filaments;
    std::vector<TriangleSelector::TriangleSplittingData> m_before;
    bool                                                 m_applied{false};
};

} // namespace

namespace {

class HeadFitDialog : public WebPageDialog
{
public:
    HeadFitDialog(const std::string &name, const std::vector<std::string> &ways, const HeadWear &initial, std::function<std::pair<int, bool>(const HeadWear &)> preview)
        : WebPageDialog(_L("Fit to Head"), "head_fit.html", wxSize(520, 380)), m_name(name), m_ways(ways), m_wear(initial), m_preview(std::move(preview))
    {
        // To one side, so the head stays in view.
        const wxRect frame = wxGetApp().mainframe->GetScreenRect();
        SetPosition(wxPoint(frame.GetRight() - GetSize().x - FromDIP(24), frame.GetTop() + FromDIP(120)));
    }
    const HeadWear &wear() const { return m_wear; }

protected:
    void on_message(const std::string &cmd, const json &data) override
    {
        if (cmd == "ready") {
            send({{"type", "object"}, {"name", m_name}, {"ways", m_ways}, {"way", m_wear.way}, {"flipped", m_wear.flipped},
                  {"keep_size", m_wear.keep_size}});
        } else if (cmd == "preview" || cmd == "keep") {
            const HeadWear wear{data.value("way", ""), data.value("flipped", false), data.value("keep_size", false)};
            if (std::find(m_ways.begin(), m_ways.end(), wear.way) == m_ways.end())
                return;
            const auto [percent, around] = m_preview(wear);
            m_wear = wear;
            if (cmd == "keep")
                EndModal(wxID_OK);
            else
                send({{"type", "fitted"}, {"percent", percent}, {"around", around}});
        } else if (cmd == "cancel")
            EndModal(wxID_CANCEL);
    }

private:
    std::string                          m_name;
    std::vector<std::string>             m_ways;
    HeadWear                             m_wear;
    std::function<std::pair<int, bool>(const HeadWear &)> m_preview;
};

} // namespace

std::optional<HeadWear> choose_head_wear(const std::string &name, const std::vector<std::string> &ways, const HeadWear &initial,
                                         std::function<std::pair<int, bool>(const HeadWear &)> preview)
{
    HeadFitDialog dialog(name, ways, initial, std::move(preview));
    if (dialog.ShowModal() != wxID_OK)
        return std::nullopt;
    return dialog.wear();
}

void show_palette_dialog()
{
    PaletteDialog dialog;
    dialog.ShowModal();
}

const ObjectGradient *object_gradient(int object_idx)
{
    const ModelObjectPtrs &objects = wxGetApp().plater()->model().objects;
    if (object_idx < 0 || object_idx >= int(objects.size()))
        return nullptr;
    const auto found = gradients().find(objects[object_idx]->id().id);
    return found == gradients().end() ? nullptr : &found->second;
}

void repaint_gradient(int object_idx, const Vec3d &direction)
{
    const ModelObjectPtrs &objects = wxGetApp().plater()->model().objects;
    if (object_idx < 0 || object_idx >= int(objects.size()) || direction.squaredNorm() < 1e-12)
        return;
    const auto found = gradients().find(objects[object_idx]->id().id);
    if (found == gradients().end())
        return;
    Plater::TakeSnapshot snapshot(wxGetApp().plater(), _u8L("Change gradient direction"));
    found->second.direction = direction.normalized();
    ColourBands::paint(*objects[object_idx], found->second.direction, found->second.filaments);
    after_painting(object_idx);
}

void show_gradient_dialog()
{
    const int object_idx = wxGetApp().plater()->get_selected_object_idx();
    if (object_idx < 0 || physical_filaments().size() < 2)
        return;
    GradientDialog dialog(object_idx);
    dialog.ShowModal();
}

void show_pattern_dialog()
{
    const int object_idx = wxGetApp().plater()->get_selected_object_idx();
    if (object_idx < 0 || physical_filaments().size() < 2)
        return;
    PatternDialog dialog(object_idx);
    dialog.ShowModal();
    if (!dialog.applied())
        dialog.restore();
}

void show_open_chooser_dialog()
{
    OpenChooserDialog dialog;
    dialog.ShowModal();
    // Choosing what to print with leads straight on to how to print it.
    if (dialog.chosen())
        show_ai_setup_dialog();
}

namespace {

// What the next send needs to continue a paused print, set by the change-settings window.
std::map<std::string, std::string> s_continuation;

// "Pause to change setting": the printer paused at the end of a layer. The user changes print settings,
// and the plate is sliced again and sent so that it carries on from the next layer.
class ChangeSettingsDialog : public WebPageDialog
{
public:
    static void open(const json &paused)
    {
        if (s_open == nullptr)
            s_open = new ChangeSettingsDialog();
        s_open->m_paused = paused;
        s_open->find_height();
        s_open->Show();
        s_open->Raise();
        if (s_open->m_ready)
            s_open->send_state();
    }

    ~ChangeSettingsDialog() override
    {
        if (s_open == this)
            s_open = nullptr;
    }

protected:
    void on_message(const std::string &cmd, const json &data) override
    {
        if (cmd == "ready") {
            m_ready = true;
            send_state();
        } else if (cmd == "check") {
            if (data.contains("layer"))
                m_paused["layer"] = data.at("layer").get<int>();
            find_height();
            send_state();
        } else if (cmd == "apply") {
            std::vector<std::pair<std::string, std::string>> changes;
            json rows = json::array();
            const PrintJournal::Settings current = PrintJournal::settings_from(wxGetApp().preset_bundle->full_config());
            for (const auto &[key, value] : data.at("changes").items())
                rows.push_back(describe_change(key, value.get<std::string>(), current, &changes));
            json dropped = json::array();
            if (!changes.empty())
                dropped = load_print_changes(changes, "Changed mid-print ");
            send_state();
            send({{"type", "applied"}, {"rows", rows}, {"dropped", dropped}});
        } else if (cmd == "send") {
            if (m_z <= 0.)
                return;
            const DynamicPrintConfig &printer = wxGetApp().preset_bundle->printers.get_edited_preset().config;
            double bed_x = 0., bed_y = 0.;
            if (const auto *area = printer.option<ConfigOptionPoints>("printable_area"))
                for (const Vec2d &point : area->values) {
                    bed_x = std::max(bed_x, point.x());
                    bed_y = std::max(bed_y, point.y());
                }
            std::string nozzles;
            for (const json &temp : m_paused.value("nozzles", json::array()))
                nozzles += (nozzles.empty() ? "" : ",") + std::to_string(temp.is_number() ? int(temp.get<double>()) : -1);
            s_continuation = {{"continueFromZ", std::to_string(m_z)},
                              {"continueBedX", std::to_string(bed_x)},
                              {"continueBedY", std::to_string(bed_y)},
                              {"continueBed", std::to_string(int(m_paused.value("bed", 0.)))},
                              {"continueChamber", std::to_string(int(m_paused.value("chamber", 0.)))},
                              {"continueNozzles", nozzles}};
            // Slice with the new settings first: the file name and the send window need a finished slice.
            m_waited = 0;
            wxPostEvent(wxGetApp().plater(), SimpleEvent(EVT_GLTOOLBAR_SLICE_PLATE));
            send({{"type", "slicing"}});
            m_slice_timer.Start(500);
        }
    }

private:
    ChangeSettingsDialog() : WebPageDialog(_L("Pause to Change Setting"), "change_settings.html", wxSize(600, 720))
    {
        Bind(wxEVT_CLOSE_WINDOW, [this](wxCloseEvent &) {
            m_slice_timer.Stop();
            s_continuation.clear();
            Destroy();
        });
        m_slice_timer.Bind(wxEVT_TIMER, [this](wxTimerEvent &) { check_slice(); });
    }

    // Waits for the slice started by "send", then opens the usual send window.
    void check_slice()
    {
        Plater    *plater = wxGetApp().plater();
        PartPlate *plate  = plater->get_partplate_list().get_curr_plate();
        ++m_waited;
        if (plater->is_background_process_slicing() || plate == nullptr || !plate->is_slice_result_ready_for_print()) {
            // Slicing stopped without a result, such as an error shown in the 3D view: 5 s idle after a 3 s start.
            m_idle_checks = m_waited > 6 && !plater->is_background_process_slicing() ? m_idle_checks + 1 : 0;
            if (m_idle_checks >= 10 || m_waited > 2 * 60 * 15) {
                m_slice_timer.Stop();
                m_idle_checks = 0;
                s_continuation.clear();
                send({{"type", "slice_failed"}});
            }
            return;
        }
        m_slice_timer.Stop();
        m_idle_checks = 0;
        Hide();
        // The usual send asks about filament slots; then the upload continues the print.
        wxGetApp().CallAfter([] {
            wxGetApp().plater()->send_gcode_legacy(PLATE_CURRENT_IDX, nullptr);
            // Cancelled before the upload took it, so nothing is waiting any more.
            s_continuation.clear();
        });
    }

    // The height of the top of the last finished layer, from the file that's printing.
    void find_height()
    {
        m_z = 0.;
        m_from.clear();
        m_problem.clear();
        const int layer  = m_paused.value("layer", 0);
        const int layers = m_paused.value("layers", 0);
        const auto try_file = [&](const std::string &path, const std::string &from) {
            if (m_z > 0. || path.empty() || !boost::filesystem::exists(path))
                return;
            const std::vector<ResumeFromLayer::Layer> found = ResumeFromLayer::scan_layers(path);
            if (int(found.size()) != layers || layer < 1 || layer >= layers)
                return;
            m_z    = found[layer - 1].z;
            m_from = from;
        };
        // A copy of what was last sent, if the printer is printing that file.
        const boost::filesystem::path folder(journal_folder());
        std::string sent_name;
        {
            boost::nowide::ifstream in((folder / "last_sent.txt").string());
            std::getline(in, sent_name);
        }
        const std::string printing = m_paused.value("file", "");
        const auto stem = [](const std::string &name) { return boost::filesystem::path(name).stem().stem().string(); };
        if (!sent_name.empty() && !printing.empty() && stem(sent_name).substr(0, 20) == stem(printing).substr(0, 20))
            try_file((folder / "last_sent.gcode").string(), "the file that was sent");
        // Otherwise the plate as sliced now, while it still has the print's settings.
        PartPlate *plate = wxGetApp().plater()->get_partplate_list().get_curr_plate();
        if (plate != nullptr && plate->is_slice_result_valid())
            try_file(plate->get_tmp_gcode_path(), "the plate sliced in Elslicer");
        if (m_z <= 0.) {
            if (layer < 1 || layer >= layers)
                m_problem = "The printer didn't say which layer it finished.";
            else
                m_problem = "Elslicer doesn't have this print's layers. Open the project that's printing, slice it with the settings it was sent with "
                            "(the layer count must be " + std::to_string(layers) + "), then press Check again.";
        }
    }

    void send_state()
    {
        const DynamicPrintConfig &print = wxGetApp().preset_bundle->prints.get_edited_preset().config;
        const auto value = [&print](const std::string &key) { return print.has(key) ? print.opt_serialize(key) : std::string(); };
        send({{"type", "state"},
              {"paused", m_paused},
              {"z", m_z},
              {"from", m_from},
              {"problem", m_problem},
              {"preset", wxGetApp().preset_bundle->prints.get_edited_preset().name},
              {"settings", {{"layer_height", value("layer_height")},
                            {"sparse_infill_density", value("sparse_infill_density")},
                            {"sparse_infill_pattern", value("sparse_infill_pattern")},
                            {"wall_loops", value("wall_loops")}}},
              {"patterns", infill_patterns()}});
    }

    static json infill_patterns()
    {
        json list = json::array();
        if (const ConfigOptionDef *def = print_config_def.get("sparse_infill_pattern"))
            for (size_t i = 0; i < def->enum_values.size(); ++i)
                list.push_back({{"value", def->enum_values[i]}, {"label", i < def->enum_labels.size() ? into_u8(_(def->enum_labels[i])) : def->enum_values[i]}});
        return list;
    }

    static inline ChangeSettingsDialog *s_open{nullptr};
    wxTimer     m_slice_timer;
    int         m_waited{0};
    int         m_idle_checks{0};
    json        m_paused;
    double      m_z{0.};
    std::string m_from, m_problem;
    bool        m_ready{false};
};

} // namespace

void show_change_settings_dialog(const json &paused)
{
    ChangeSettingsDialog::open(paused);
}

bool print_continuation_waiting()
{
    return !s_continuation.empty();
}

std::map<std::string, std::string> take_print_continuation()
{
    std::map<std::string, std::string> taken;
    taken.swap(s_continuation);
    return taken;
}

void show_resume_dialog(int layer)
{
    ResumeDialog dialog(layer);
    dialog.ShowModal();
}

class SettingGuideDialog : public WebPageDialog
{
public:
    SettingGuideDialog(Tab *tab, const std::string &page, const std::string &section, const std::vector<std::string> &keys)
        : WebPageDialog(_L("Settings guide"), "setting_guide.html", wxSize(860, 780)), m_tab(tab), m_page(page), m_section(section), m_keys(keys)
    {}

protected:
    void on_message(const std::string &cmd, const json &data) override
    {
        if (cmd == "ready") {
            send(context());
        } else if (cmd == "apply") {
            apply(data.value("changes", json::object()));
            EndModal(wxID_OK);
        } else if (cmd == "cancel") {
            EndModal(wxID_CANCEL);
        }
    }

public:
    // One value as text. List settings keep one value per nozzle; the guide shows and sets them all alike.
    static std::string text_of(const ConfigOption *option)
    {
        if (const auto *list = dynamic_cast<const ConfigOptionVectorBase *>(option); list != nullptr)
            return list->size() > 0 ? list->vserialize().front() : std::string();
        return option->serialize();
    }

    // What the setting is: its type, limits and choices, from the settings' own definitions.
    static json definition(const std::string &key)
    {
        const ConfigOptionDef *def = print_config_def.get(key);
        if (def == nullptr)
            return json::object();
        static const std::map<ConfigOptionType, const char *> kinds = {
            {coFloat, "number"}, {coFloats, "number"}, {coInt, "int"}, {coInts, "int"}, {coPercent, "percent"}, {coPercents, "percent"},
            {coFloatOrPercent, "number_or_percent"}, {coFloatsOrPercents, "number_or_percent"}, {coBool, "bool"}, {coBools, "bool"},
            {coEnum, "enum"}, {coEnums, "enum"}, {coString, "text"}, {coStrings, "text"}, {coPoint, "text"}, {coPoints, "text"}};
        const auto kind = kinds.find(def->type);
        json out = {{"label", _u8L(def->label.c_str())}, {"kind", kind != kinds.end() ? kind->second : "text"}, {"unit", def->sidetext.empty() ? std::string() : _u8L(def->sidetext.c_str())}};
        if (def->min > -FLT_MAX)
            out["min"] = def->min;
        if (def->max < FLT_MAX)
            out["max"] = def->max;
        if (def->default_value)
            out["default"] = text_of(def->default_value.get());
        if (!def->enum_values.empty()) {
            json options = json::array();
            for (size_t i = 0; i < def->enum_values.size(); ++i)
                options.push_back({{"value", def->enum_values[i]},
                                   {"label", i < def->enum_labels.size() ? _u8L(def->enum_labels[i].c_str()) : def->enum_values[i]}});
            out["options"] = options;
        }
        return out;
    }

private:
    // The section's settings with their values, and what the explanations are worked out for: the printer,
    // its filaments and the objects on the plate.
    json context() const
    {
        const PresetBundle       &bundle  = *wxGetApp().preset_bundle;
        const DynamicPrintConfig &values  = *m_tab->get_config();
        const DynamicPrintConfig &printer = bundle.printers.get_edited_preset().config;
        json settings = json::array();
        for (const std::string &key : m_keys)
            if (const ConfigOption *option = values.option(key))
                settings.push_back({{"key", key}, {"value", text_of(option)}, {"def", definition(key)}});
        // Every other print setting too, as some explanations depend on them.
        json all = json::object();
        for (const std::string &key : values.keys())
            if (const ConfigOption *option = values.option(key))
                all[key] = text_of(option);
        const auto first = [&printer](const char *key, double fallback) {
            const auto *option = printer.option<ConfigOptionFloats>(key);
            return option != nullptr && !option->values.empty() ? option->values.front() : fallback;
        };
        const auto filament_first = [&bundle](const char *key) -> json {
            const ConfigOption *option = bundle.filaments.get_edited_preset().config.option(key);
            return option != nullptr ? json(text_of(option)) : json();
        };

        json        objects = json::array();
        const auto *is_mixed = bundle.project_config.option<ConfigOptionBools>("filament_is_mixed");
        const auto *gradient = bundle.project_config.option<ConfigOptionBools>("filament_mixed_gradient");
        bool        uses_mix = false, uses_up_gradient = false, uses_aimed_gradient = false;
        std::set<unsigned int> filaments;
        for (const ModelObject *object : wxGetApp().plater()->model().objects) {
            if (object->instances.empty() || HeadReference::is_head(*object))
                continue;
            const BoundingBoxf3 box = object->instance_bounding_box(0);
            objects.push_back({{"name", object->name}, {"height", box.size().z()}, {"width", box.size().x()}, {"depth", box.size().y()}});
            for (unsigned int filament : GradientDirection::used_filaments(*object)) {
                filaments.insert(filament);
                const size_t i = filament - 1;
                if (is_mixed != nullptr && i < is_mixed->values.size() && is_mixed->values[i]) {
                    uses_mix = true;
                    if (gradient != nullptr && i < gradient->values.size() && gradient->values[i])
                        (GradientDirection::of(*object) ? uses_aimed_gradient : uses_up_gradient) = true;
                }
            }
        }
        return {{"type", "section"},
                {"page", m_page},
                {"section", m_section},
                {"for_objects", m_tab->type() != Preset::TYPE_PRINT},
                {"settings", settings},
                {"values", all},
                {"printer", bundle.printers.get_edited_preset().name},
                {"nozzle", first("nozzle_diameter", 0.4)},
                {"min_layer", first("min_layer_height", 0.07)},
                {"max_layer", first("max_layer_height", 0.3)},
                {"filament", bundle.filament_presets.empty() ? std::string() : bundle.filament_presets.front()},
                {"filament_type", filament_first("filament_type")},
                {"max_volumetric_speed", filament_first("filament_max_volumetric_speed")},
                {"objects", objects},
                {"filaments", filaments.size()},
                {"uses_mix", uses_mix},
                {"uses_up_gradient", uses_up_gradient},
                {"uses_aimed_gradient", uses_aimed_gradient},
                {"colours", bundle.project_config.option<ConfigOptionStrings>("filament_colour")->values}};
    }

    // Puts the chosen values in, as typing them into the tab would: the print settings, or the object's.
    void apply(const json &changes)
    {
        if (!changes.is_object() || changes.empty())
            return;
        const DynamicPrintConfig &current = *m_tab->get_config();
        DynamicPrintConfig        config;
        for (const auto &[key, value] : changes.items()) {
            if (!value.is_string() || current.option(key) == nullptr ||
                std::find(m_keys.begin(), m_keys.end(), key) == m_keys.end())
                continue;
            std::string text = value.get<std::string>();
            if (const auto *list = dynamic_cast<const ConfigOptionVectorBase *>(current.option(key)))
                for (size_t i = 1; i < list->size(); ++i)
                    text += "," + value.get<std::string>();
            try {
                config.set_deserialize_strict(key, text);
            } catch (const std::exception &) {
                // A value the setting doesn't take is left out.
            }
        }
        if (!config.empty())
            m_tab->apply_guide_changes(config);
    }

    Tab                     *m_tab;
    std::string              m_page, m_section;
    std::vector<std::string> m_keys;
};

// ---------------------------------------------------------------------------
// Ask Elai: answers about the app from what is built in, without an AI service
// ---------------------------------------------------------------------------

// The page matches questions against written answers and every setting's name, place, tooltip and settings guide
// text, all sent from here. Its buttons change settings the way typing them in would, open a setting's page, or
// open one of the app's tools. The window stays open beside the app, so answers can be tried while it is up.
class ElaiDialog : public WebPageDialog
{
public:
    ElaiDialog() : WebPageDialog(_L("Ask Elai"), "elai.html", wxSize(560, 760)), m_alive(std::make_shared<bool>(true))
    {
        // Closing destroys the window, so the next opening loads the settings as they are then.
        Bind(wxEVT_CLOSE_WINDOW, [](wxCloseEvent &) {
            if (s_open != nullptr) {
                s_open->Destroy();
                s_open = nullptr;
            }
        });
    }

    static void show()
    {
        if (s_open == nullptr) {
            s_open = new ElaiDialog();
            s_open->Show();
        }
        s_open->Raise();
    }

protected:
    void on_message(const std::string &cmd, const json &data) override
    {
        const auto alive = std::weak_ptr<bool>(m_alive);
        const auto send_if_open = [this, alive](const json &message) {
            if (!alive.expired())
                send(message);
        };
        if (AI::handle_settings_message("elai", cmd, data, send_if_open))
            return;
        if (cmd == "ready") {
            send(context());
            send(AI::settings_message("elai"));
        } else if (cmd == "ai_ask") {
            const json id = data.value("id", json());
            AI::ask_elai({{"instructions", data.value("instructions", "")}, {"prompt", data.value("prompt", "")}, {"choices", data.value("choices", json::array())},
                          {"write", data.value("write", false)}},
                         [send_if_open, id](const json &reply) {
                             json message = reply;
                             message["type"] = "ai_reply";
                             message["id"]   = id;
                             send_if_open(message);
                         });
        } else if (cmd == "set")
            apply(data.value("changes", json::object()));
        else if (cmd == "show") {
            const std::string key = data.value("key", std::string());
            const Preset::Type type = type_of(data.value("type", std::string()));
            if (type != Preset::TYPE_INVALID)
                wxGetApp().CallAfter([key, type]() {
                    for (const Search::Option &option : wxGetApp().sidebar().get_searcher().index().all_options())
                        if (option.opt_key() == key && option.type == type) {
                            wxGetApp().sidebar().jump_to_option(key, type, option.category);
                            wxGetApp().mainframe->Raise();
                            return;
                        }
                    wxGetApp().sidebar().jump_to_option(key, type, std::wstring());
                    wxGetApp().mainframe->Raise();
                });
        } else if (cmd == "run") {
            const std::string what = data.value("what", std::string());
            wxGetApp().CallAfter([what]() {
                if (what == "resume")
                    show_resume_dialog();
                else if (what == "ai_setup")
                    show_ai_setup_dialog();
                else if (what == "gradient")
                    show_gradient_dialog();
                else if (what == "palette")
                    show_palette_dialog();
            });
        }
    }

private:
    static inline ElaiDialog *s_open{nullptr};
    std::shared_ptr<bool>     m_alive;

    static const char *type_name(Preset::Type type)
    {
        return type == Preset::TYPE_PRINT ? "print" : type == Preset::TYPE_FILAMENT ? "filament" : type == Preset::TYPE_PRINTER ? "printer" : "";
    }
    static Preset::Type type_of(const std::string &name)
    {
        return name == "print" ? Preset::TYPE_PRINT : name == "filament" ? Preset::TYPE_FILAMENT : name == "printer" ? Preset::TYPE_PRINTER : Preset::TYPE_INVALID;
    }
    static const DynamicPrintConfig *config_of(Preset::Type type)
    {
        Tab *tab = wxGetApp().get_tab(type);
        return tab != nullptr ? tab->get_config() : nullptr;
    }

    // Every setting the app lists, where it is and its value now; and what the settings guide's explanations are
    // worked out for.
    json context() const
    {
        json settings = json::array();
        std::set<std::pair<std::string, int>> seen;
        for (const Search::Option &option : wxGetApp().sidebar().get_searcher().index().all_options()) {
            const std::string key = option.opt_key();
            const char *type = type_name(option.type);
            const DynamicPrintConfig *config = config_of(option.type);
            if (*type == '\0' || config == nullptr || !seen.insert({key, int(option.type)}).second)
                continue;
            const ConfigOption *value = config->option(key);
            if (value == nullptr)
                continue;
            std::string label = option.display_label.empty() ? into_u8(option.label_local) : option.display_label;
            // Field labels like "Other layers" or "Length" only make sense beside their group; use the full name.
            if (const ConfigOptionDef *def = print_config_def.get(key); def != nullptr && !def->full_label.empty())
                label = into_u8(wxGetTranslation(from_u8(def->full_label)));
            settings.push_back({{"key", key}, {"type", type}, {"label", label}, {"page", into_u8(option.category_local)},
                                {"group", into_u8(option.group_local)}, {"tooltip", option.tooltip},
                                {"value", SettingGuideDialog::text_of(value)}, {"def", SettingGuideDialog::definition(key)}});
        }

        // The search index only holds a tab's settings once that tab has been built, so filament and printer
        // settings are often missing from it; take those from the selected presets and their definitions.
        const PresetBundle &bundle = *wxGetApp().preset_bundle;
        for (const Preset::Type type : {Preset::TYPE_PRINT, Preset::TYPE_FILAMENT, Preset::TYPE_PRINTER}) {
            const DynamicPrintConfig *config = config_of(type);
            if (config == nullptr)
                config = type == Preset::TYPE_PRINT    ? &bundle.prints.get_edited_preset().config :
                         type == Preset::TYPE_FILAMENT ? &bundle.filaments.get_edited_preset().config :
                                                         &bundle.printers.get_edited_preset().config;
            for (const std::string &key : config->keys()) {
                const ConfigOptionDef *def = print_config_def.get(key);
                if (def == nullptr || def->label.empty() || def->mode == comDevelop || !seen.insert({key, int(type)}).second)
                    continue;
                const std::string label = into_u8(wxGetTranslation(from_u8(def->full_label.empty() ? def->label : def->full_label)));
                const std::string page  = def->category.empty() ? std::string() : into_u8(wxGetTranslation(from_u8(def->category)));
                settings.push_back({{"key", key}, {"type", type_name(type)}, {"label", label}, {"page", page}, {"group", ""},
                                    {"tooltip", def->tooltip.empty() ? std::string() : into_u8(wxGetTranslation(from_u8(def->tooltip)))},
                                    {"value", SettingGuideDialog::text_of(config->option(key))},
                                    {"def", SettingGuideDialog::definition(key)}});
            }
        }

        json values = json::object();
        if (const DynamicPrintConfig *print = config_of(Preset::TYPE_PRINT))
            for (const std::string &key : print->keys())
                values[key] = SettingGuideDialog::text_of(print->option(key));
        const DynamicPrintConfig &printer = bundle.printers.get_edited_preset().config;
        const auto first = [&printer](const char *key, double fallback) {
            const auto *option = printer.option<ConfigOptionFloats>(key);
            return option != nullptr && !option->values.empty() ? option->values.front() : fallback;
        };
        const auto filament_first = [&bundle](const char *key) -> json {
            const ConfigOption *option = bundle.filaments.get_edited_preset().config.option(key);
            return option != nullptr ? json(SettingGuideDialog::text_of(option)) : json();
        };
        json objects = json::array();
        for (const ModelObject *object : wxGetApp().plater()->model().objects) {
            if (object->instances.empty() || HeadReference::is_head(*object))
                continue;
            const BoundingBoxf3 box = object->instance_bounding_box(0);
            objects.push_back({{"name", object->name}, {"height", box.size().z()}, {"width", box.size().x()}, {"depth", box.size().y()}});
        }
        const json guide = {{"values", values},
                            {"printer", bundle.printers.get_edited_preset().name},
                            {"nozzle", first("nozzle_diameter", 0.4)},
                            {"min_layer", first("min_layer_height", 0.07)},
                            {"max_layer", first("max_layer_height", 0.3)},
                            {"filament", bundle.filament_presets.empty() ? std::string() : bundle.filament_presets.front()},
                            {"filament_type", filament_first("filament_type")},
                            {"max_volumetric_speed", filament_first("filament_max_volumetric_speed")},
                            {"objects", objects},
                            {"filaments", bundle.filament_presets.size()},
                            {"colours", bundle.project_config.option<ConfigOptionStrings>("filament_colour")->values}};
        return {{"type", "context"}, {"settings", settings}, {"guide", guide}};
    }

    // Puts the values in as typing them into each tab would, then tells the page what each setting is now.
    void apply(const json &changes)
    {
        if (!changes.is_object())
            return;
        std::map<Preset::Type, DynamicPrintConfig> by_type;
        for (const auto &[key, change] : changes.items()) {
            const Preset::Type type = type_of(change.value("type", std::string()));
            const DynamicPrintConfig *current = config_of(type);
            if (current == nullptr || current->option(key) == nullptr || !change.contains("value") || !change["value"].is_string())
                continue;
            std::string text = change["value"].get<std::string>();
            if (const auto *list = dynamic_cast<const ConfigOptionVectorBase *>(current->option(key)))
                for (size_t i = 1; i < list->size(); ++i)
                    text += "," + change["value"].get<std::string>();
            try {
                by_type[type].set_deserialize_strict(key, text);
            } catch (const std::exception &) {
                // A value the setting doesn't take is left out.
            }
        }
        json now = json::object();
        for (const auto &[type, config] : by_type) {
            if (config.empty())
                continue;
            wxGetApp().get_tab(type)->apply_guide_changes(config);
            const DynamicPrintConfig *current = config_of(type);
            for (const std::string &key : config.keys())
                now[key] = SettingGuideDialog::text_of(current->option(key));
        }
        send({{"type", "changed"}, {"values", now}});
    }
};

void show_elai()
{
    ElaiDialog::show();
}

void show_setting_guide(Tab *tab, const std::string &page, const std::string &section, const std::vector<std::string> &keys)
{
    if (tab == nullptr || keys.empty())
        return;
    SettingGuideDialog dialog(tab, page, section, keys);
    dialog.ShowModal();
}

void show_ai_setup_dialog()
{
    AISetupDialog dialog;
    dialog.ShowModal();
}

namespace {

// ---------------------------------------------------------------------------
// Folding box
// ---------------------------------------------------------------------------

FoldBox::Params fold_box_params(const json &data)
{
    FoldBox::Params p;
    const std::string style = data.value("style", "tray");
    p.style       = style == "mailer" ? FoldBox::Style::Mailer : style == "tray_lid" ? FoldBox::Style::TrayAndLid : FoldBox::Style::Tray;
    p.length      = data.value("length", p.length);
    p.width       = data.value("width", p.width);
    p.height      = data.value("height", p.height);
    p.outside     = data.value("outside", false);
    p.lid_depth   = data.value("lid_depth", 0.);
    p.lid_fit     = data.value("lid_fit", p.lid_fit);
    p.thumb_notch = data.value("thumb_notch", true);
    p.sheet       = data.value("sheet", p.sheet);
    p.hinge       = data.value("hinge", p.hinge);
    p.groove      = data.value("groove", 0.);
    return p;
}

// Each loop of a shape as [[x, y], ...], moved by -origin, for the page to draw with the even-odd rule.
json loops_json(const ExPolygons &shape, const Vec2d &origin)
{
    json loops = json::array();
    for (const ExPolygon &expolygon : shape)
        for (const Polygon &polygon : to_polygons(expolygon)) {
            json loop = json::array();
            for (const Point &point : polygon.points) {
                const Vec2d p = unscale(point) - origin;
                loop.push_back({std::round(p.x() * 100.) / 100., std::round(p.y() * 100.) / 100.});
            }
            loops.push_back(std::move(loop));
        }
    return loops;
}

class FoldBoxDialog : public WebPageDialog
{
public:
    FoldBoxDialog() : WebPageDialog(_L("Folding Box"), "fold_box.html", wxSize(900, 700)) {}

protected:
    void on_message(const std::string &cmd, const json &data) override
    {
        if (cmd == "ready") {
            const BoundingBoxf bed = wxGetApp().plater()->build_volume().bounding_volume2d();
            const DynamicPrintConfig &config = wxGetApp().preset_bundle->full_config();
            send({{"type", "printer"},
                  {"bed", {bed.size().x(), bed.size().y()}},
                  {"layer", config.opt_float("layer_height")},
                  {"first_layer", config.opt_float("initial_layer_print_height")}});
            return;
        }
        if (cmd != "preview" && cmd != "add")
            return;
        const FoldBox::Params params = fold_box_params(data);
        const FoldBox::Layout layout = FoldBox::make(params);
        if (cmd == "preview") {
            json pieces = json::array();
            for (const FoldBox::Piece &piece : layout.pieces) {
                const BoundingBoxf box = piece.size();
                pieces.push_back({{"name", piece.name},
                                  {"size", {box.size().x(), box.size().y()}},
                                  {"sheet", loops_json(piece.sheet, box.min)},
                                  {"hinges", loops_json(piece.hinges, box.min)}});
            }
            const char *problem = layout.problem == FoldBox::Problem::TooSmall      ? "too_small" :
                                  layout.problem == FoldBox::Problem::HingeTooThick ? "hinge_too_thick" :
                                  layout.problem == FoldBox::Problem::TooThin       ? "too_thin" :
                                                                                      "";
            send({{"type", "layout"},
                  {"problem", problem},
                  {"inside", {layout.inside.x(), layout.inside.y(), layout.inside.z()}},
                  {"outside", {layout.outside.x(), layout.outside.y(), layout.outside.z()}},
                  {"pieces", pieces}});
            return;
        }
        if (layout.problem != FoldBox::Problem::None)
            return;
        Plater::TakeSnapshot snapshot(wxGetApp().plater(), _u8L("Add folding box"));
        for (const FoldBox::Piece &piece : layout.pieces) {
            const TriangleMesh sheet(FoldBox::extrude(piece.sheet, 0., params.sheet));
            const TriangleMesh hinges(FoldBox::extrude(piece.hinges, 0., params.hinge));
            // TRN Names of the two parts of a folding box printed flat: the full-thickness sheet and the thin fold lines.
            wxGetApp().obj_list()->load_mesh_object({{&sheet, _L("Sheet")}, {&hinges, _L("Fold lines")}},
                                                    // TRN Names of the pieces of a folding box.
                                                    piece.name == "Lid" ? _L("Folding box lid") : _L("Folding box"));
        }
        wxGetApp().plater()->update();
        EndModal(wxID_OK);
    }
};

// ---------------------------------------------------------------------------
// Origami animals
// ---------------------------------------------------------------------------

class OrigamiDialog : public WebPageDialog
{
public:
    // model: object and instance index of an object to fold up, if one is selected. start_with_model opens on it.
    OrigamiDialog(std::optional<std::pair<int, int>> model, bool start_with_model)
        : WebPageDialog(_L("Origami Animal"), "origami.html", wxSize(980, 720)), m_start_with_model(start_with_model && model)
    {
        if (model) {
            const ModelObject *object = wxGetApp().plater()->model().objects[model->first];
            const Transform3d  placed = object->instances[model->second]->get_matrix();
            m_source                  = object->raw_indexed_triangle_set();
            for (Vec3f &v : m_source.vertices)
                v = (placed * v.cast<double>()).cast<float>();
            m_name = object->name;
        }
    }

protected:
    void on_message(const std::string &cmd, const json &data) override
    {
        if (cmd == "ready") {
            const DynamicPrintConfig &config = wxGetApp().preset_bundle->full_config();
            json                      model  = nullptr;
            if (!m_source.indices.empty())
                model = {{"name", m_name}, {"size", bounding_box(m_source).size().maxCoeff()}};
            send({{"type", "printer"},
                  {"bed", {bed().x(), bed().y()}},
                  {"layer", config.opt_float("layer_height")},
                  {"first_layer", config.opt_float("initial_layer_print_height")},
                  {"model", model},
                  {"start", m_start_with_model ? "model" : ""}});
            return;
        }
        if (cmd != "preview" && cmd != "add")
            return;

        const std::string kind = data.value("kind", "animal");
        // What to unfold: one shape, or for an animal each of its parts, which glue together afterwards.
        std::vector<std::pair<std::string, Papercraft::Shape>> parts;
        wxString                                             name;
        if (kind == "model") {
            if (m_source.indices.empty())
                return;
            const int faces = std::clamp(data.value("faces", 120), 20, 600);
            if (faces != m_simplified_faces) {
                wxBusyCursor busy;
                m_simplified       = Papercraft::simplify(m_source, faces);
                m_simplified_faces = faces;
            }
            Papercraft::Shape   shape{m_simplified, {}};
            const BoundingBoxf3 box   = bounding_box(shape.mesh);
            const double        scale = std::clamp(data.value("size", 150.), 10., 2000.) / std::max(box.size().maxCoeff(), 1e-6);
            for (Vec3f &v : shape.mesh.vertices)
                v = ((v.cast<double>() - box.center()) * scale).cast<float>();
            parts.emplace_back(m_name, std::move(shape));
            // TRN Name of an object folded up from flat printed sheets. %1% is the object's or the animal's name.
            name = format_wxstr(_L("%1%, origami"), m_name);
        } else if (kind == "animal") {
            const auto list = data.find("parts");
            if (list == data.end() || !list->is_array())
                return;
            for (const json &part : *list) {
                if (!part.is_object() || !part.contains("v") || !part.contains("f") || !part["v"].is_array() || !part["f"].is_array())
                    continue;
                Papercraft::Shape shape;
                for (const json &v : part["v"])
                    if (v.is_array() && v.size() == 3 && v[0].is_number() && v[1].is_number() && v[2].is_number())
                        shape.mesh.vertices.emplace_back(v[0].get<float>(), v[1].get<float>(), v[2].get<float>());
                    else
                        shape.mesh.vertices.emplace_back(0.f, 0.f, 0.f);
                const int count = int(shape.mesh.vertices.size());
                for (const json &f : part["f"]) {
                    if (!f.is_array() || f.size() != 3 || !f[0].is_number_integer() || !f[1].is_number_integer() || !f[2].is_number_integer())
                        continue;
                    const stl_triangle_vertex_indices face(f[0].get<int>(), f[1].get<int>(), f[2].get<int>());
                    if (face.minCoeff() >= 0 && face.maxCoeff() < count)
                        shape.mesh.indices.emplace_back(face);
                }
                if (!shape.mesh.indices.empty())
                    parts.emplace_back(part.value("name", std::string()), std::move(shape));
            }
            name = format_wxstr(_L("%1%, origami"), from_u8(data.value("name", std::string())));
        } else {
            const std::string animal = data.value("animal", "fox");
            const Papercraft::Animal which = animal == "wolf"   ? Papercraft::Animal::Wolf :
                                             animal == "cat"    ? Papercraft::Animal::Cat :
                                             animal == "bear"   ? Papercraft::Animal::Bear :
                                             animal == "rabbit" ? Papercraft::Animal::Rabbit :
                                                                  Papercraft::Animal::Fox;
            parts.emplace_back(animal, Papercraft::mask(which, std::clamp(data.value("width", 150.), 60., 400.)));
            // TRN The animal masks. %1% is the animal.
            static const std::map<std::string, std::string> animal_names = {
                {"fox", L("Fox")}, {"wolf", L("Wolf")}, {"cat", L("Cat")}, {"bear", L("Bear")}, {"rabbit", L("Rabbit")}};
            const auto found = animal_names.find(animal);
            name = format_wxstr(_L("%1% mask, origami"), _(found == animal_names.end() ? animal_names.at("fox") : found->second));
        }

        Papercraft::Params params;
        params.sheet   = data.value("sheet", params.sheet);
        params.hinge   = data.value("hinge", params.hinge);
        params.tabs    = data.value("tabs", true);
        params.numbers = data.value("numbers", true);
        params.bed     = bed();
        // Every part unfolded, numbering its cuts on from the last part's, and all their pieces packed onto plates.
        Papercraft::Problem         problem = parts.empty() ? Papercraft::Problem::Empty : Papercraft::Problem::None;
        std::vector<FoldBox::Piece> pieces;
        std::vector<int>            piece_part;
        std::vector<Papercraft::Net> nets;
        int                         folds = 0, joins = 0;
        {
            wxBusyCursor busy;
            for (size_t i = 0; i < parts.size() && problem == Papercraft::Problem::None; ++i) {
                Papercraft::Net net = Papercraft::unfold(parts[i].second.mesh, parts[i].second.holes, params);
                problem = net.problem;
                params.first_number += net.joins;
                folds += net.folds;
                joins += net.joins;
                for (FoldBox::Piece &piece : net.pieces) {
                    pieces.push_back(std::move(piece));
                    piece_part.push_back(int(i));
                }
                net.pieces.clear();
                nets.push_back(std::move(net));
            }
        }
        // An animal is coloured by part, anything else by the piece it prints on.
        const bool by_part = kind == "animal";
        const std::vector<std::vector<Papercraft::Placement>> plates =
            problem == Papercraft::Problem::None ? Papercraft::pack(pieces, params.bed, 4.) : std::vector<std::vector<Papercraft::Placement>>();

        if (cmd == "preview") {
            const char *problem_name = problem == Papercraft::Problem::Empty         ? "empty" :
                                       problem == Papercraft::Problem::HingeTooThick ? "hinge_too_thick" :
                                       problem == Papercraft::Problem::TooThin       ? "too_thin" :
                                       problem == Papercraft::Problem::FaceTooBig    ? "face_too_big" :
                                                                                       "";
            json parts_json = json::array();
            if (by_part)
                for (const auto &part : parts)
                    parts_json.push_back({{"name", part.first}});
            else
                for (size_t i = 0; i < pieces.size(); ++i)
                    parts_json.push_back({{"name", "piece " + std::to_string(i + 1)}});
            json plates_json = json::array();
            for (const auto &plate : plates) {
                json placed = json::array();
                for (const Papercraft::Placement &at : plate) {
                    const Vec2d origin = pieces[at.piece].size().min - at.at;
                    placed.push_back({{"part", by_part ? piece_part[at.piece] : at.piece},
                                      {"sheet", loops_json(pieces[at.piece].sheet, origin)},
                                      {"hinges", loops_json(pieces[at.piece].hinges, origin)}});
                }
                plates_json.push_back(std::move(placed));
            }
            json   vertices = json::array(), faces = json::array(), face_part = json::array();
            size_t first_piece = 0;
            BoundingBoxf3 folded;
            for (size_t i = 0; i < nets.size(); ++i) {
                const int offset = int(vertices.size());
                for (const Vec3f &v : nets[i].mesh.vertices) {
                    vertices.push_back({std::round(v.x() * 10.f) / 10.f, std::round(v.y() * 10.f) / 10.f, std::round(v.z() * 10.f) / 10.f});
                    folded.merge(v.cast<double>());
                }
                for (size_t f = 0; f < nets[i].mesh.indices.size(); ++f) {
                    const auto &face = nets[i].mesh.indices[f];
                    faces.push_back({face[0] + offset, face[1] + offset, face[2] + offset});
                    face_part.push_back(by_part ? int(i) : int(first_piece) + nets[i].face_piece[f]);
                }
                first_piece += std::count(piece_part.begin(), piece_part.end(), int(i));
            }
            const Vec3d size = folded.defined ? folded.size() : Vec3d::Zero();
            send({{"type", "net"},
                  {"problem", problem_name},
                  {"parts", parts_json},
                  {"plates", plates_json},
                  {"pieces", pieces.size()},
                  // A mask is made x across, y up; everything else stands with z up.
                  {"mesh", {{"v", vertices}, {"f", faces}, {"part", face_part}, {"up", kind == "mask" ? "y" : "z"}}},
                  {"folded", {size.x(), size.y(), size.z()}},
                  {"folds", folds},
                  {"joins", joins}});
            return;
        }
        if (problem != Papercraft::Problem::None || plates.empty())
            return;

        // One object for each plate, its pieces laid out as packed.
        Plater::TakeSnapshot snapshot(wxGetApp().plater(), _u8L("Add origami"));
        for (size_t p = 0; p < plates.size(); ++p) {
            TriangleMesh sheet, hinges;
            for (const Papercraft::Placement &at : plates[p]) {
                const Vec2d  shift = at.at - pieces[at.piece].size().min;
                TriangleMesh s(FoldBox::extrude(pieces[at.piece].sheet, 0., params.sheet));
                TriangleMesh h(FoldBox::extrude(pieces[at.piece].hinges, 0., params.hinge));
                s.translate(float(shift.x()), float(shift.y()), 0.f);
                h.translate(float(shift.x()), float(shift.y()), 0.f);
                sheet.merge(s);
                hinges.merge(h);
            }
            // TRN An origami shape's name and which of its plates this is: "Elephant, origami, plate 1 of 2".
            const wxString plate_name = plates.size() == 1 ? name : format_wxstr(_L("%1%, plate %2% of %3%"), name, p + 1, plates.size());
            wxGetApp().obj_list()->load_mesh_object({{&sheet, _L("Sheet")}, {&hinges, _L("Fold lines")}}, plate_name);
        }
        wxGetApp().plater()->update();
        EndModal(wxID_OK);
    }

private:
    static Vec2d bed()
    {
        const BoundingBoxf bed = wxGetApp().plater()->build_volume().bounding_volume2d();
        return bed.size();
    }

    bool                 m_start_with_model{false};
    indexed_triangle_set m_source, m_simplified;
    int                  m_simplified_faces{0};
    std::string          m_name;
};

// ---------------------------------------------------------------------------
// Nesting doll copies
// ---------------------------------------------------------------------------

class NestingDollDialog : public WebPageDialog
{
public:
    // pieces: object and instance indices, the pieces of one thing, such as the two halves of an egg.
    explicit NestingDollDialog(std::vector<std::pair<int, int>> pieces)
        : WebPageDialog(_L("Nesting Doll Copy"), "nesting_doll.html", wxSize(520, 440)), m_pieces(std::move(pieces))
    {}

protected:
    void on_message(const std::string &cmd, const json &data) override
    {
        Model &model = wxGetApp().plater()->model();
        if (cmd == "ready") {
            json names = json::array();
            for (const auto &[object_idx, instance_idx] : m_pieces)
                names.push_back(model.objects[object_idx]->name);
            send({{"type", "object"}, {"names", names}});
            return;
        }
        if (cmd == "cancel") {
            EndModal(wxID_CANCEL);
            return;
        }
        if (cmd != "make")
            return;
        const double gap   = std::clamp(data.value("gap", 0.4), 0.05, 10.);
        const int    count = std::clamp(data.value("count", 1), 1, 12);

        std::vector<indexed_triangle_set> meshes;
        for (const auto &[object_idx, instance_idx] : m_pieces) {
            const ModelObject   *object = model.objects[object_idx];
            const Transform3d    placed = object->instances[instance_idx]->get_matrix();
            indexed_triangle_set mesh   = object->raw_indexed_triangle_set();
            for (Vec3f &v : mesh.vertices)
                v = (placed * v.cast<double>()).cast<float>();
            meshes.push_back(std::move(mesh));
        }
        std::vector<std::vector<NestingDoll::Fit>> fits;
        {
            wxBusyCursor busy;
            fits = NestingDoll::nest_together(meshes, gap, count);
        }
        for (size_t i = 0; i < m_pieces.size(); ++i)
            if (fits[i].empty() || fits[i].front().problem != NestingDoll::Problem::None) {
                send({{"type", "problem"},
                      {"name", model.objects[m_pieces[i].first]->name},
                      {"problem", !fits[i].empty() && fits[i].front().problem == NestingDoll::Problem::NoRoom ? "no_room" : "not_hollow"}});
                return;
            }

        Plater::TakeSnapshot snapshot(wxGetApp().plater(), _u8L("Add nesting doll copies"));
        // Each piece's copies stand on the bed in a row beside it, to print on their own: inside the piece they would
        // start in mid air, the gap above its floor.
        std::vector<size_t> added;
        for (size_t p = 0; p < m_pieces.size(); ++p) {
            ModelObject         *object   = model.objects[m_pieces[p].first];
            const ModelInstance *instance = object->instances[m_pieces[p].second];
            const Transform3d    placed   = instance->get_matrix();
            const BoundingBoxf3  original = object->instance_bounding_box(m_pieces[p].second);
            double               x        = original.max.x() + 5.;
            for (size_t i = 0; i < fits[p].size(); ++i) {
                ModelObject *copy = model.add_object(*object);
                // TRN Name of a smaller copy made to fit inside an object. %1% is the object's name, %2% counts the copies.
                copy->name = format(_u8L("%1%, nested %2%"), object->name, i + 1);
                copy->clear_instances();
                ModelInstance *copy_instance = copy->add_instance(*instance);
                copy_instance->set_transformation(Geometry::Transformation(fits[p][i].transform * placed));
                copy->invalidate_bounding_box();
                const BoundingBoxf3 box = copy->instance_bounding_box(0);
                copy_instance->set_offset(copy_instance->get_offset() + Vec3d(x - box.min.x(), original.center().y() - box.center().y(), -box.min.z()));
                copy->invalidate_bounding_box();
                x += box.size().x() + 5.;
                added.push_back(model.objects.size() - 1);
            }
        }
        // Every piece has the same sizes.
        json scales = json::array();
        for (const NestingDoll::Fit &fit : fits.front())
            scales.push_back(int(std::round(fit.scale * 100.)));
        wxGetApp().obj_list()->paste_objects_into_list(added);
        wxGetApp().plater()->update();
        send({{"type", "made"}, {"scales", scales}, {"asked", count}, {"pieces", m_pieces.size()}});
    }

private:
    std::vector<std::pair<int, int>> m_pieces;
};

} // namespace

void show_fold_box_dialog()
{
    FoldBoxDialog dialog;
    dialog.ShowModal();
}

namespace {

// ---------------------------------------------------------------------------
// Lampshades and lithophanes
// ---------------------------------------------------------------------------

// A closed sheet from its page: a grid of nu by nv points, each with a front and a back position, joined along its
// edges, and round when it wraps. The same triangles as sheetIndices() in lampkit.js.
indexed_triangle_set sheet_mesh(int nu, int nv, bool wrap, const float *points)
{
    indexed_triangle_set its;
    its.vertices.reserve(size_t(2) * nu * nv);
    for (size_t k = 0; k < size_t(2) * nu * nv; ++k)
        its.vertices.emplace_back(points[3 * k], points[3 * k + 1], points[3 * k + 2]);
    const auto F = [nu](int i, int j) { return j * nu + i; };
    const auto B = [nu, nv](int i, int j) { return nu * nv + j * nu + i; };
    const auto add = [&its](int a, int b, int c) { its.indices.emplace_back(a, b, c); };
    const int cols = wrap ? nu : nu - 1, t = nv - 1;
    for (int j = 0; j + 1 < nv; ++j)
        for (int i = 0; i < cols; ++i) {
            const int k = (i + 1) % nu;
            add(F(i, j), F(k, j), F(k, j + 1)); add(F(i, j), F(k, j + 1), F(i, j + 1));
            add(B(i, j), B(k, j + 1), B(k, j)); add(B(i, j), B(i, j + 1), B(k, j + 1));
        }
    for (int i = 0; i < cols; ++i) {
        const int k = (i + 1) % nu;
        add(F(k, 0), F(i, 0), B(i, 0)); add(F(k, 0), B(i, 0), B(k, 0));
        add(F(i, t), F(k, t), B(k, t)); add(F(i, t), B(k, t), B(i, t));
    }
    if (!wrap) {
        const int r = nu - 1;
        for (int j = 0; j + 1 < nv; ++j) {
            add(F(0, j), F(0, j + 1), B(0, j + 1)); add(F(0, j), B(0, j + 1), B(0, j));
            add(F(r, j + 1), F(r, j), B(r, j)); add(F(r, j + 1), B(r, j), B(r, j + 1));
        }
    }
    // Where the sheet has no thickness (the empty parts of a lace or a design laid over a heightfield) its front
    // and back would lie on each other as a skin of no volume, and a solid turned about its axis has a whole row of
    // points on that axis. Share points in the same place, then drop the faces that collapse or fold onto one
    // another, so only the solid parts are left, closed where they thin to nothing.
    const size_t half = size_t(nu) * nv;
    std::vector<int> same(2 * half);
    bool flat = false;
    {
        std::unordered_map<uint64_t, int> first;
        first.reserve(2 * half);
        const auto bits = [](float f) { f += 0.f; uint32_t u; std::memcpy(&u, &f, 4); return uint64_t(u); }; // -0 is 0
        for (size_t k = 0; k < 2 * half; ++k) {
            const Vec3f &v = its.vertices[k];
            const uint64_t h = bits(v.x()) * 0x9E3779B97F4A7C15ull ^ bits(v.y()) * 0xC2B2AE3D27D4EB4Full ^ bits(v.z());
            auto [it, inserted] = first.emplace(h, int(k));
            // A hash shared by different points keeps them apart; only the same place is shared.
            same[k] = !inserted && its.vertices[it->second] == v ? it->second : int(k);
            flat |= same[k] != int(k);
        }
    }
    if (flat) {
        std::vector<stl_triangle_vertex_indices> kept;
        kept.reserve(its.indices.size());
        // A triangle by its corners in order, so one and its mirror image are the same key, at any grid size.
        struct Key { int a, b, c; bool operator==(const Key &o) const { return a == o.a && b == o.b && c == o.c; } };
        struct Hash { size_t operator()(const Key &k) const { return (size_t(k.a) * 0x9E3779B97F4A7C15ull) ^ (size_t(k.b) * 0xC2B2AE3D27D4EB4Full) ^ size_t(k.c); } };
        std::unordered_map<Key, int, Hash> count;
        count.reserve(its.indices.size());
        const auto key = [](stl_triangle_vertex_indices t) {
            std::sort(t.data(), t.data() + 3);
            return Key{t[0], t[1], t[2]};
        };
        for (auto &t : its.indices) {
            for (int c = 0; c < 3; ++c)
                t[c] = same[t[c]];
            if (t[0] != t[1] && t[1] != t[2] && t[0] != t[2])
                ++count[key(t)];
        }
        for (const auto &t : its.indices)
            if (t[0] != t[1] && t[1] != t[2] && t[0] != t[2] && count[key(t)] == 1)
                kept.push_back(t);
        its.indices = std::move(kept);
        its_compactify_vertices(its);
    }
    // Which way round the triangles face depends on how the page laid the grid out; outwards encloses a positive volume.
    if (its_volume(its) < 0.f)
        its_flip_triangles(its);
    return its;
}

} // namespace

// data.pauses: [{z, message}], heights the print stops at, such as to lay fabric over the first layers. They go on
// the current plate, each before the layer printed at z, replacing a pause already there.
static void add_maker_pauses(const json &data)
{
    const auto it = data.find("pauses");
    if (it == data.end() || !it->is_array() || it->empty())
        return;
    Plater                        *plater = wxGetApp().plater();
    std::vector<CustomGCode::Item> &items = plater->model().plates_custom_gcodes[plater->get_partplate_list().get_curr_plate_index()].gcodes;
    for (const json &pause : *it) {
        const double z = pause.is_object() ? pause.value("z", 0.) : 0.;
        if (!(z > 0.) || z > 1000.)
            continue;
        items.erase(std::remove_if(items.begin(), items.end(),
                                   [z](const CustomGCode::Item &item) { return item.type == CustomGCode::PausePrint && std::abs(item.print_z - z) < EPSILON; }),
                    items.end());
        items.push_back(CustomGCode::Item{z, CustomGCode::PausePrint, 1, std::string(), pause.value("message", std::string())});
    }
    std::sort(items.begin(), items.end());
}

json maker_printer_info()
{
    const BoundingBoxf        bed    = wxGetApp().plater()->build_volume().bounding_volume2d();
    const DynamicPrintConfig &config = wxGetApp().preset_bundle->full_config();
    return json{{"type", "printer"},
                {"bed", {bed.size().x(), bed.size().y()}},
                {"height", config.opt_float("printable_height")},
                {"layer", config.opt_float("layer_height")},
                {"first_layer", config.opt_float("initial_layer_print_height")},
                {"api", Makers::API},
                // Sheets of any size have their flat parts removed; before, only those under a million points did.
                {"large_sheets", true},
                // The add message may carry pauses; pause_gcode says whether the printer has G-code for one.
                {"pauses", true},
                {"pause_gcode", !boost::algorithm::trim_copy(config.opt_string("machine_pause_gcode")).empty()}};
}

// data.objects: [{name, parts: [{name, sheets}]}], each object added beside the one before.
bool add_maker_objects(const json &data)
{
    // TRN Undo history: a lampshade, lithophane, box, stamp, bag, star map or frame made in its maker and added to the plate.
    Plater::TakeSnapshot snapshot(wxGetApp().plater(), _u8L("Add model"));
    bool added = false;
    for (const json &object : data.value("objects", json::array())) {
        std::vector<TriangleMesh> meshes;
        std::vector<wxString>     names;
        std::vector<int>          extruders;
        for (const json &part : object.value("parts", json::array())) {
            indexed_triangle_set its;
            for (const json &sheet : part.value("sheets", json::array())) {
                const int  nu = sheet.value("nu", 0), nv = sheet.value("nv", 0);
                const bool wrap = sheet.value("wrap", false);
                const wxMemoryBuffer points = wxBase64Decode(wxString::FromUTF8(sheet.value("pos", std::string())));
                if (nu < 2 || nv < 2 || points.GetDataLen() != size_t(2) * nu * nv * 3 * sizeof(float))
                    continue;
                std::vector<float> floats(size_t(2) * nu * nv * 3);
                std::memcpy(floats.data(), points.GetData(), points.GetDataLen());
                its_merge(its, sheet_mesh(nu, nv, wrap, floats.data()));
            }
            if (its.indices.empty())
                continue;
            meshes.emplace_back(std::move(its));
            names.push_back(from_u8(part.value("name", std::string())));
            extruders.push_back(part.value("extruder", 0));
        }
        if (meshes.empty())
            continue;
        std::vector<std::pair<const TriangleMesh *, wxString>> parts;
        for (size_t k = 0; k < meshes.size(); ++k)
            parts.emplace_back(&meshes[k], names[k]);
        wxGetApp().obj_list()->load_mesh_object(parts, from_u8(object.value("name", std::string("Model"))));
        // A part may ask for its own filament, such as a QR code inlaid in a second colour.
        if (ModelObject *loaded = wxGetApp().plater()->model().objects.back(); loaded && loaded->volumes.size() == meshes.size())
            for (size_t k = 0; k < meshes.size(); ++k)
                if (extruders[k] > 0)
                    for (ModelVolume *volume : loaded->volumes)
                        if (volume->name == into_u8(names[k]))
                            volume->config.set("extruder", extruders[k]);
        // The next object looks for an empty place on the plate, so this one must be in the scene first.
        wxGetApp().plater()->update();
        added = true;
    }
    if (added)
        add_maker_pauses(data);
    return added;
}

namespace {

// A page that makes a model from closed sheets and adds it to the plate: the lampshade, lithophane, box, stamp, bag, star map, frame, mask, card embosser and tulle card makers.
class SheetMakerDialog : public WebPageDialog
{
public:
    SheetMakerDialog(const wxString &title, const std::string &page) : WebPageDialog(title, page, wxSize(1060, 760)) {}
    SheetMakerDialog(const wxString &title, const PageFile &page) : WebPageDialog(title, page, wxSize(1060, 760)) {}

protected:
    void on_message(const std::string &cmd, const json &data) override
    {
        if (cmd == "ready") {
            send(maker_printer_info());
        } else if (cmd == "pick_image")
            pick_image();
        else if (cmd == "add")
            add(data);
    }

private:
    void pick_image()
    {
        wxFileDialog dialog(this, _L("Choose a picture"), wxEmptyString, wxEmptyString,
                            "Pictures (*.jpg;*.jpeg;*.png;*.bmp;*.gif;*.tif;*.tiff)|*.jpg;*.jpeg;*.png;*.bmp;*.gif;*.tif;*.tiff",
                            wxFD_OPEN | wxFD_FILE_MUST_EXIST);
        if (dialog.ShowModal() != wxID_OK)
            return;
        wxImage image;
        if (!image.LoadFile(dialog.GetPath()) || !image.IsOk()) {
            send({{"type", "image"}, {"error", _u8L("That picture could not be read.")}});
            return;
        }
        // The page only needs as much detail as it prints: about a pixel per tenth of a millimetre.
        const int most = 2000, w = image.GetWidth(), h = image.GetHeight();
        if (std::max(w, h) > most) {
            const double scale = double(most) / std::max(w, h);
            image.Rescale(std::max(1, int(w * scale)), std::max(1, int(h * scale)), wxIMAGE_QUALITY_HIGH);
        }
        if (image.HasAlpha()) {
            // Clear parts print as white, the thinnest.
            wxImage flat(image.GetWidth(), image.GetHeight());
            flat.SetRGB(wxRect(0, 0, image.GetWidth(), image.GetHeight()), 255, 255, 255);
            flat.Paste(image, 0, 0, wxIMAGE_ALPHA_BLEND_COMPOSE);
            image = flat;
        }
        wxMemoryOutputStream out;
        image.SetOption(wxIMAGE_OPTION_QUALITY, 92);
        image.SaveFile(out, wxBITMAP_TYPE_JPEG);
        std::vector<unsigned char> bytes(out.GetSize());
        out.CopyTo(bytes.data(), bytes.size());
        send({{"type", "image"},
              {"name", into_u8(wxFileName(dialog.GetPath()).GetFullName())},
              {"data", "data:image/jpeg;base64," + wxBase64Encode(bytes.data(), bytes.size()).ToStdString()}});
    }

    void add(const json &data)
    {
        if (add_maker_objects(data))
            EndModal(wxID_OK);
    }
};

// An installed maker plugin. Besides the calls every maker page makes (ready, pick_image, add, close) it may keep
// saved values of its own (store_set, sent back at start as {type: "store", data}) and, when its maker.json asks for
// "ai", put one question to the AI service chosen in AI Setup, answered as JSON matching the page's schema.
class MakerDialog : public SheetMakerDialog
{
public:
    explicit MakerDialog(const Makers::Maker &maker)
        : SheetMakerDialog(from_u8(maker.name), PageFile{maker.page()}), m_maker(maker), m_alive(std::make_shared<bool>(true))
    {}
    ~MakerDialog() override { *m_alive = false; }

protected:
    void on_message(const std::string &cmd, const json &data) override
    {
        if (cmd == "store_set") {
            if (!Makers::store_set(m_maker.id, data.value("key", std::string()), data.contains("value") ? data["value"] : json()))
                BOOST_LOG_TRIVIAL(warning) << "Maker " << m_maker.id << ": its saved values weren't kept (over 1 MB?)";
        } else if (cmd == "ai") {
            // Not on the stack of the page's message: asking first may show a dialog.
            std::weak_ptr<bool> alive = m_alive;
            wxGetApp().CallAfter([this, alive, data] {
                if (!alive.expired())
                    ask(data);
            });
        } else {
            SheetMakerDialog::on_message(cmd, data);
            if (cmd == "ready") {
                send({{"type", "maker"}, {"id", m_maker.id}, {"version", m_maker.version}, {"api", Makers::API}});
                send({{"type", "store"}, {"data", Makers::store(m_maker.id)}});
            }
        }
    }

private:
    Makers::Maker         m_maker;
    std::shared_ptr<bool> m_alive;

    void ask(const json &data)
    {
        const std::string id   = data.value("id", std::string());
        const auto        fail = [&](const std::string &error) { send({{"type", "ai"}, {"id", id}, {"error", error}}); };
        if (!m_maker.may("ai"))
            return fail(_u8L("This maker isn't allowed to use the AI service."));
        if (!AI::usable("setup"))
            return fail(_u8L("Choose an AI service in AI Setup first (Elslicer menu), then try again."));
        // A maker from outside asks once before it spends the user's AI credit; the ones shipped with Elslicer say so on their page.
        const std::string allowed = "elslicer_maker_ai_" + m_maker.id;
        if (m_maker.source != "bundled" && wxGetApp().app_config->get(allowed) != "1") {
            // TRN %1% is a maker's name, %2% the AI service, such as "Claude (Anthropic)".
            MessageDialog ok(this, format_wxstr(_L("%1% wants to ask your AI service, %2%. Each question is billed by that service. Allow it for this maker?"),
                                                from_u8(m_maker.name), from_u8(AI::provider_label("setup"))),
                             _L("Use the AI service?"), wxYES_NO | wxICON_QUESTION);
            if (ok.ShowModal() != wxID_YES)
                return fail(_u8L("Not allowed."));
            wxGetApp().app_config->set(allowed, "1");
        }
        AI::Request request;
        request.system = data.value("system", std::string());
        request.tools  = json::array({{{"name", data.value("name", std::string("answer"))},
                                       {"description", data.value("description", std::string("The answer."))},
                                       {"input_schema", data.value("schema", json{{"type", "object"}})}}});
        request.messages   = json::array({{{"role", "user"}, {"content", data.value("prompt", std::string())}}});
        request.max_tokens = std::clamp(data.value("max_tokens", 2000), 100, 8000);
        request.timeout_s  = 90;
        std::weak_ptr<bool> alive = m_alive;
        AI::chat(AI::choice("setup"), request, [this, alive, id](const AI::Reply &reply) {
            if (alive.expired())
                return;
            if (!reply.ok) {
                send({{"type", "ai"}, {"id", id}, {"error", reply.error}});
                return;
            }
            for (const json &block : reply.content)
                if (block.value("type", "") == "tool_use") {
                    send({{"type", "ai"}, {"id", id}, {"answer", block.value("input", json::object())}, {"provider", AI::provider_label("setup")}});
                    return;
                }
            std::string text;
            for (const json &block : reply.content)
                text += block.value("text", "");
            send({{"type", "ai"}, {"id", id}, {"error", text.empty() ? _u8L("The AI service gave no answer.") : text}});
        });
    }
};

// Get More Makers: the makers installed and the ones in the catalogue on ai.itzkin.com, to install, update or remove.
class MakersDialog : public WebPageDialog
{
public:
    MakersDialog() : WebPageDialog(_L("Makers"), "makers.html", wxSize(860, 680)), m_alive(std::make_shared<bool>(true)) {}
    ~MakersDialog() override { *m_alive = false; }
    std::string open_after;

protected:
    void on_message(const std::string &cmd, const json &data) override
    {
        const std::string   id    = data.value("id", std::string());
        std::weak_ptr<bool> alive = m_alive;
        if (cmd == "ready") {
            send_state();
            Makers::fetch_catalog([this, alive](const json &catalog, const std::string &error) {
                if (alive.expired())
                    return;
                wxGetApp().app_config->set("elslicer_makers_checked", std::to_string(time(nullptr)));
                refresh_make_menus();
                send({{"type", "catalog"}, {"catalog", catalog}, {"error", error}});
            });
        } else if (cmd == "install") {
            const json catalog = Makers::cached_catalog();
            for (const json &entry : catalog.is_object() ? catalog.value("makers", json::array()) : json::array())
                if (entry.value("id", "") == id) {
                    Makers::download(entry, [this, alive, id](const std::string &error) {
                        if (alive.expired())
                            return;
                        refresh_make_menus();
                        send_state();
                        send({{"type", "done"}, {"id", id}, {"error", error}});
                    });
                    return;
                }
            send({{"type", "done"}, {"id", id}, {"error", _u8L("That maker isn't in the catalogue.")}});
        } else if (cmd == "remove") {
            Makers::remove(id);
            refresh_make_menus();
            send_state();
        } else if (cmd == "open") {
            open_after = id;
            wxGetApp().CallAfter([this, alive] {
                if (!alive.expired())
                    EndModal(wxID_OK);
            });
        } else if (cmd == "install_file") {
            wxGetApp().CallAfter([this, alive] {
                if (!alive.expired())
                    install_from_file();
            });
        } else if (cmd == "link")
            wxLaunchDefaultBrowser("https://ai.itzkin.com/makers/");
    }

private:
    std::shared_ptr<bool> m_alive;

    void send_state()
    {
        json list = json::array();
        for (const Makers::Maker &m : Makers::installed())
            list.push_back({{"id", m.id}, {"name", m.name}, {"description", m.description}, {"version", m.version},
                            {"author", m.author}, {"source", m.source}, {"permissions", m.permissions}});
        send({{"type", "state"}, {"installed", list}, {"catalog", Makers::cached_catalog()}, {"api", Makers::API}});
    }

    void install_from_file()
    {
        wxFileDialog dialog(this, _L("Install a maker"), wxEmptyString, wxEmptyString,
                            _L("Makers") + " (*.elmaker;*.html;*.htm)|*.elmaker;*.html;*.htm", wxFD_OPEN | wxFD_FILE_MUST_EXIST);
        if (dialog.ShowModal() != wxID_OK)
            return;
        const std::string path  = into_u8(dialog.GetPath());
        const bool        page  = boost::iends_with(path, ".html") || boost::iends_with(path, ".htm");
        const std::string error = page ? Makers::install_page(path) : Makers::install_file(path, "local");
        refresh_make_menus();
        send_state();
        send({{"type", "done"}, {"id", ""}, {"error", error}, {"file", into_u8(wxFileName(dialog.GetPath()).GetFullName())}});
    }
};

} // namespace

void show_maker(const std::string &id)
{
    const std::vector<Makers::Maker> makers = Makers::installed();
    if (const Makers::Maker *maker = Makers::find(makers, id)) {
        MakerDialog dialog(*maker);
        dialog.ShowModal();
    } else
        show_error(wxGetApp().mainframe, _L("That maker isn't installed. Find it in Make > Get More Makers."));
}

namespace {
// The Phone Remote page: on or off, and the code that pairs a phone.
class PhoneRemoteDialog : public WebPageDialog
{
public:
    PhoneRemoteDialog() : WebPageDialog(_L("Phone Remote"), "remote.html", wxSize(760, 640)) {}

protected:
    void on_message(const std::string &cmd, const json &data) override
    {
        if (cmd == "toggle")
            Remote::set_enabled(data.value("on", false));
        else if (cmd == "unpair")
            Remote::new_link();
        send(Remote::page_state());
    }
};
} // namespace

void show_phone_remote()
{
    PhoneRemoteDialog dialog;
    dialog.ShowModal();
}

void show_get_makers()
{
    std::string open;
    {
        MakersDialog dialog;
        dialog.ShowModal();
        open = dialog.open_after;
    }
    if (!open.empty())
        show_maker(open);
}

// The Make menus, filled from the installed makers and the ones built in, and filled again when makers change.
namespace {
struct MakeMenu
{
    wxWeakRef<wxMenu> menu;
    wxEvtHandler     *handler;
};
std::vector<MakeMenu> make_menus;

void fill_make_menu(wxMenu *menu, wxEvtHandler *handler)
{
    while (menu->GetMenuItemCount() > 0)
        menu->Destroy(menu->FindItemByPosition(0));
    struct Item
    {
        wxString              name, help;
        std::function<void()> open;
    };
    std::vector<Item> items;
    for (const Makers::Maker &m : Makers::installed()) {
        const std::string id = m.id;
        items.push_back({from_u8(m.name), from_u8(m.description), [id] { show_maker(id); }});
    }
    // These two work on the selected object too, so they stay part of Elslicer.
    items.push_back({_L("Folding Box"), _L("Make a box that prints flat and folds up by hand, without glue"), [] { show_fold_box_dialog(); }});
    items.push_back({_L("Origami Animal"), _L("Make a folded animal or mask, or fold up the selected object, from flat sheets"), [] { show_origami_dialog(); }});
    std::sort(items.begin(), items.end(), [](const Item &a, const Item &b) { return a.name.CmpNoCase(b.name) < 0; });
    for (const Item &item : items) {
        const auto open = item.open;
        append_menu_item(menu, wxID_ANY, item.name + dots, item.help, [open](wxCommandEvent &) { open(); }, "", handler);
    }
    menu->AppendSeparator();
    const int updates = Makers::updates_available();
    const wxString more = updates > 0 ? format_wxstr(_L_PLURAL("Get More Makers (%1% update)", "Get More Makers (%1% updates)", updates), updates)
                                      : _L("Get More Makers");
    append_menu_item(menu, wxID_ANY, more + dots, _L("Install, update or remove makers, from ai.itzkin.com"),
                     [](wxCommandEvent &) { show_get_makers(); }, "", handler);
}
} // namespace

void append_make_menu(wxMenu *menu, wxEvtHandler *handler)
{
    make_menus.erase(std::remove_if(make_menus.begin(), make_menus.end(), [](const MakeMenu &m) { return !m.menu; }), make_menus.end());
    make_menus.push_back({menu, handler});
    fill_make_menu(menu, handler);
    // Once a day, see whether the catalogue has newer makers, so the menu can say so.
    static bool checked = false;
    if (!checked) {
        checked = true;
        const std::string last = wxGetApp().app_config->get("elslicer_makers_checked");
        const time_t      now  = time(nullptr);
        if (last.empty() || now - std::atoll(last.c_str()) > 24 * 3600)
            wxGetApp().CallAfter([now] {
                Makers::fetch_catalog([now](const json &catalog, const std::string &) {
                    if (!catalog.is_null()) {
                        wxGetApp().app_config->set("elslicer_makers_checked", std::to_string(now));
                        refresh_make_menus();
                    }
                });
            });
    }
}

void refresh_make_menus()
{
    for (const MakeMenu &m : make_menus)
        if (m.menu)
            fill_make_menu(m.menu, m.handler);
}


namespace {

// The whole objects selected, each with one instance.
std::vector<std::pair<int, int>> selected_pieces()
{
    const Selection &selection = wxGetApp().plater()->canvas3D()->get_selection();
    std::vector<std::pair<int, int>> pieces;
    if (!selection.is_single_full_instance() && !selection.is_multiple_full_instance() && !selection.is_single_full_object() &&
        !selection.is_multiple_full_object())
        return pieces;
    const int objects = int(wxGetApp().plater()->model().objects.size());
    for (const auto &[object_idx, instances] : selection.get_content())
        if (object_idx >= 0 && object_idx < objects && !instances.empty())
            pieces.emplace_back(object_idx, *instances.begin());
    return pieces;
}

} // namespace

bool can_make_nesting_doll() { return !selected_pieces().empty(); }

void show_origami_dialog(bool from_selection)
{
    const std::vector<std::pair<int, int>> pieces = selected_pieces();
    std::optional<std::pair<int, int>>     model;
    if (!pieces.empty())
        model = pieces.front();
    OrigamiDialog dialog(model, from_selection);
    dialog.ShowModal();
}

void show_nesting_doll_dialog()
{
    std::vector<std::pair<int, int>> pieces = selected_pieces();
    if (pieces.empty())
        return;
    NestingDollDialog dialog(std::move(pieces));
    dialog.ShowModal();
}


// ---------------------------------------------------------------------------------------------------------------
// A dissolvable base: a block of soluble filament (PVA) from the bed up to a height, cut to the object's exact shape
// and added to it as a part, so it holds up everything below that height with no gap and washes away afterwards.
namespace {

const char *DISSOLVABLE_BASE_NAME = "Dissolvable base";

bool is_dissolvable_base(const ModelVolume *volume) { return volume->is_model_part() && volume->name == DISSOLVABLE_BASE_NAME; }

// The object's parts as placed on the bed, leaving out a base added before.
indexed_triangle_set placed_mesh(const ModelObject &object, int instance_idx)
{
    indexed_triangle_set out;
    const Transform3d placed = object.instances[instance_idx]->get_matrix();
    for (const ModelVolume *volume : object.volumes)
        if (volume->is_model_part() && !is_dissolvable_base(volume)) {
            TriangleMesh mesh = volume->mesh();
            mesh.transform(placed * volume->get_matrix(), true);
            its_merge(out, mesh.its);
        }
    return out;
}

// How high the base should reach: to the top of the highest face that hangs out more than 45°, or, with none, to
// where the object is first at its widest. Also whether it found an overhang.
std::pair<double, bool> suggested_base_height(const indexed_triangle_set &mesh)
{
    double top = -1.;
    for (const auto &f : mesh.indices) {
        const Vec3f &a = mesh.vertices[f[0]], &b = mesh.vertices[f[1]], &c = mesh.vertices[f[2]];
        const Vec3f  n = (b - a).cross(c - a);
        const float  l = n.norm();
        if (l < 1e-12f || n.z() / l > -0.72f || std::min({a.z(), b.z(), c.z()}) < 0.3f)
            continue;
        top = std::max(top, double(std::max({a.z(), b.z(), c.z()})));
    }
    if (top > 0.)
        return {top, true};
    // The width of the object at heights 0.5 mm apart, from where its faces cross each height.
    const BoundingBoxf3 bb = bounding_box(mesh);
    const int           bins = std::clamp(int(bb.size().z() / 0.5), 2, 400);
    std::vector<BoundingBoxf> widths(bins);
    for (const auto &f : mesh.indices)
        for (int e = 0; e < 3; ++e) {
            const Vec3f &p = mesh.vertices[f[e]], &q = mesh.vertices[f[(e + 1) % 3]];
            const double lo = std::min(p.z(), q.z()), hi = std::max(p.z(), q.z());
            for (int k = std::max(0, int(std::ceil((lo - bb.min.z()) / bb.size().z() * bins))); k < bins; ++k) {
                const double z = bb.min.z() + bb.size().z() * (k + 0.5) / bins;
                if (z > hi)
                    break;
                if (hi - lo < 1e-9)
                    continue;
                const double t = (z - p.z()) / (q.z() - p.z());
                widths[k].merge(Vec2d(p.x() + t * (q.x() - p.x()), p.y() + t * (q.y() - p.y())));
            }
        }
    auto area = [](const BoundingBoxf &b) { return b.defined ? b.size().x() * b.size().y() : 0.; };
    double most = 0.;
    for (const BoundingBoxf &w : widths)
        most = std::max(most, area(w));
    for (int k = 0; k < bins; ++k)
        if (area(widths[k]) >= 0.97 * most)
            return {std::max(0.5, bb.min.z() + bb.size().z() * (k + 0.5) / bins), false};
    return {bb.min.z() + bb.size().z() / 3., false};
}

// The choices last used, kept between openings.
json last_base_settings()
{
    try { return json::parse(wxGetApp().app_config->get("elslicer_dissolvable_base")); } catch (...) { return json::object(); }
}

class DissolvableBaseDialog : public WebPageDialog
{
public:
    explicit DissolvableBaseDialog(std::vector<std::pair<int, int>> pieces)
        : WebPageDialog(_L("Dissolvable Base"), "dissolvable_base.html", wxSize(560, 620)), m_pieces(std::move(pieces))
    {}

protected:
    void on_message(const std::string &cmd, const json &data) override
    {
        Model &model = wxGetApp().plater()->model();
        if (cmd == "ready") {
            json objects = json::array();
            double top = 0.;
            for (const auto &[object_idx, instance_idx] : m_pieces) {
                const indexed_triangle_set mesh = placed_mesh(*model.objects[object_idx], instance_idx);
                const auto [height, overhang]   = suggested_base_height(mesh);
                top = std::max(top, std::ceil(bounding_box(mesh).max.z()));
                objects.push_back({{"name", model.objects[object_idx]->name}, {"height", std::round(height * 2.) / 2.}, {"overhang", overhang}});
            }
            const DynamicPrintConfig       &config  = wxGetApp().preset_bundle->full_config();
            const auto                     *soluble = config.option<ConfigOptionBools>("filament_soluble");
            const std::vector<std::string> &names   = wxGetApp().preset_bundle->filament_presets;
            json filaments = json::array();
            int  pick      = 0;
            for (size_t i = 0; i < names.size(); ++i) {
                const bool s = soluble != nullptr && i < soluble->values.size() && soluble->values[i];
                if (s && pick == 0)
                    pick = int(i) + 1;
                filaments.push_back({{"index", i + 1}, {"name", names[i]}, {"soluble", s}});
            }
            if (pick == 0)
                pick = int(names.size());
            const auto *tower = wxGetApp().preset_bundle->prints.get_edited_preset().config.option<ConfigOptionBool>("enable_prime_tower");
            send({{"type", "object"},
                  {"objects", objects},
                  {"top", top},
                  {"filaments", filaments},
                  {"pick", pick},
                  {"tower", tower != nullptr && tower->value},
                  {"last", last_base_settings()}});
            return;
        }
        if (cmd != "make" && cmd != "cancel")
            return;

        const std::string mode = data.value("mode", std::string("each"));
        const bool   same     = mode == "same", only_layers = mode == "layers";
        const int    layers   = std::clamp(data.value("lift", 0), 0, 3);
        const double fixed    = data.value("height", 0.);
        const double margin   = std::clamp(data.value("margin", 2.), 0., 30.);
        const int    filament = std::max(1, data.value("filament", 1));
        json last = last_base_settings();
        last["mode"] = mode;
        last["lift"] = layers;
        last["margin"] = margin;
        last["filament"] = filament;
        if (same)
            last["height"] = fixed;
        wxGetApp().app_config->set("elslicer_dissolvable_base", last.dump());
        if (cmd == "cancel") {
            EndModal(wxID_CANCEL);
            return;
        }
        if (only_layers && layers == 0) {
            send({{"type", "problem"}, {"text", into_u8(_L("Choose how many layers to lift the objects on."))}});
            return;
        }
        if (same && fixed < 0.5) {
            send({{"type", "problem"}, {"text", into_u8(_L("Make the base at least 0.5 mm high."))}});
            return;
        }

        // Each object's base, cut to its shape before anything changes, so one that fails changes nothing.
        // With layers to lift it on, the object goes up by their height, so it never touches the plate. An object
        // lifted before is first put back down on the bed.
        const DynamicPrintConfig &print = wxGetApp().preset_bundle->prints.get_edited_preset().config;
        std::vector<TriangleMesh> bases;
        std::vector<double>       raise;
        {
            wxBusyCursor busy;
            for (const auto &[object_idx, instance_idx] : m_pieces) {
                const ModelObject &object = *model.objects[object_idx];
                TriangleMesh       placed(placed_mesh(object, instance_idx));
                const double layer = object.config.has("layer_height") ? object.config.opt_float("layer_height") : print.opt_float("layer_height");
                const double lift  = layers == 0 ? 0. : print.opt_float("initial_layer_print_height") + (layers - 1) * layer;
                raise.push_back(lift - placed.bounding_box().min.z());
                placed.translate(0.f, 0.f, float(raise.back()));
                const indexed_triangle_set &mesh = placed.its;
                const BoundingBoxf3         bb   = bounding_box(mesh);
                double height = only_layers ? lift : same ? std::max(fixed, lift) : suggested_base_height(mesh).first;
                height = std::min(height, bb.max.z());
                std::vector<TriangleMesh> cut;
                if (height >= 0.15) {
                    TriangleMesh block(its_make_cube(bb.size().x() + 2 * margin, bb.size().y() + 2 * margin, height));
                    block.translate(float(bb.min.x() - margin), float(bb.min.y() - margin), 0.f);
                    // Only the layers under it: they meet the object at its bottom and nothing is in the way.
                    if (height <= lift + 1e-6)
                        cut.push_back(std::move(block));
                    else
                        MeshBoolean::mcut::make_boolean(block, placed, cut, "A_NOT_B");
                }
                if (cut.empty() || cut.front().empty()) {
                    send({{"type", "problem"},
                          {"text", format(_L("The base for %1% could not be cut to its shape. It may not be closed; try Fix Model first."), object.name)}});
                    return;
                }
                bases.push_back(std::move(cut.front()));
            }
        }

        Plater::TakeSnapshot snapshot(wxGetApp().plater(), _u8L("Add dissolvable base"));
        for (size_t n = 0; n < m_pieces.size(); ++n) {
            const auto &[object_idx, instance_idx] = m_pieces[n];
            ModelObject *object = model.objects[object_idx];
            for (int i = int(object->volumes.size()) - 1; i >= 0; --i)
                if (is_dissolvable_base(object->volumes[i]))
                    object->delete_volume(size_t(i));
            // Up (or back down) by the layers' height, as seen from the object.
            const Vec3d up = object->instances[instance_idx]->get_matrix_no_offset().inverse() * Vec3d(0., 0., raise[n]);
            if (std::abs(raise[n]) > 1e-6)
                for (ModelVolume *v : object->volumes)
                    v->set_offset(v->get_offset() + up);
            TriangleMesh base = std::move(bases[n]);
            base.transform(object->instances[instance_idx]->get_matrix().inverse(), true);
            ModelVolume *volume = object->add_volume(std::move(base), ModelVolumeType::MODEL_PART);
            volume->name = DISSOLVABLE_BASE_NAME;
            volume->config.set_key_value("extruder", new ConfigOptionInt(filament));
            // First among the parts: where parts overlap, each later part takes the room from the ones before, so the
            // object keeps all of its own.
            std::rotate(object->volumes.begin(), object->volumes.end() - 1, object->volumes.end());
            wxGetApp().obj_list()->reorder_volumes_and_get_selection(object_idx);
            wxGetApp().plater()->get_view3D_canvas3D()->update_instance_printable_state_for_object(size_t(object_idx));
        }
        if (data.value("tower", false))
            if (Tab *tab = wxGetApp().get_tab(Preset::TYPE_PRINT)) {
                DynamicPrintConfig change;
                change.set_key_value("enable_prime_tower", new ConfigOptionBool(true));
                tab->load_config(change);
            }
        EndModal(wxID_OK);
    }

private:
    std::vector<std::pair<int, int>> m_pieces;
};

} // namespace

bool can_add_dissolvable_base() { return !selected_pieces().empty(); }

void show_dissolvable_base_dialog()
{
    std::vector<std::pair<int, int>> pieces = selected_pieces();
    if (pieces.empty())
        return;
    DissolvableBaseDialog dialog(std::move(pieces));
    dialog.ShowModal();
}


// ---------------------------------------------------------------------------------------------------------------
// The once-a-month "enjoying it?" question and the Ko-fi link, as in the other itzkin apps (Donate.swift there).
// It asks only after three days of use. Donating, or saying you already have, pauses it for a year in every itzkin
// app (the shared "com.itzkin.apps" preferences hold the date); anything else pauses it for a month.
namespace {

const char *DONATION_PAGE = "https://ko-fi.com/eladitzkin";
constexpr long long DAY_SECONDS = 24 * 3600, MONTH_SECONDS = 30 * DAY_SECONDS, YEAR_SECONDS = 365 * DAY_SECONDS;

long long config_number(const std::string &key)
{
    try { return std::stoll(wxGetApp().app_config->get(key)); } catch (...) { return 0; }
}
void set_config_number(const std::string &key, long long value) { wxGetApp().app_config->set(key, std::to_string(value)); }

// Until when a donation keeps every itzkin app quiet, as seconds since 1970; 0 if none.
long long donated_until()
{
#ifdef __APPLE__
    long long until = 0;
    if (CFPropertyListRef value = CFPreferencesCopyAppValue(CFSTR("donatedUntil"), CFSTR("com.itzkin.apps"))) {
        if (CFGetTypeID(value) == CFDateGetTypeID())
            until = (long long) (CFDateGetAbsoluteTime((CFDateRef) value) + kCFAbsoluteTimeIntervalSince1970);
        CFRelease(value);
    }
    return until;
#else
    return config_number("elslicer_donated_until");
#endif
}
void set_donated_until(long long until)
{
#ifdef __APPLE__
    // A date, as the Swift apps write it, so a donation through any of them quiets the others.
    CFDateRef date = CFDateCreate(nullptr, double(until) - kCFAbsoluteTimeIntervalSince1970);
    CFPreferencesSetAppValue(CFSTR("donatedUntil"), date, CFSTR("com.itzkin.apps"));
    CFPreferencesAppSynchronize(CFSTR("com.itzkin.apps"));
    CFRelease(date);
#else
    set_config_number("elslicer_donated_until", until);
#endif
}

void record_day_of_use()
{
    const long long today = (long long) std::time(nullptr) / DAY_SECONDS;
    if (config_number("elslicer_last_use_day") == today)
        return;
    set_config_number("elslicer_last_use_day", today);
    set_config_number("elslicer_use_days", config_number("elslicer_use_days") + 1);
}

void ask_about_donation()
{
    const long long now = (long long) std::time(nullptr);
    MessageDialog like(wxGetApp().mainframe,
                       format_wxstr(_L("You've used it on %1% days so far."), config_number("elslicer_use_days")),
                       _L("Enjoying Elslicer?"), wxICON_QUESTION);
    like.AddButton(wxID_YES, _L("Yes, I like it"), true);
    like.AddButton(wxID_NO, _L("Not really"), false);
    if (like.ShowModal() != wxID_YES) {
        set_config_number("elslicer_next_donation_ask", now + MONTH_SECONDS);
        return;
    }
    MessageDialog give(wxGetApp().mainframe,
                       _L("Elslicer is free and made by one person. If it saves you a failed print, a coffee on Ko-fi helps keep it going."),
                       _L("Glad to hear it!"), wxICON_INFORMATION);
    give.AddButton(wxID_YES, _L("Buy me a coffee"), true);
    give.AddButton(wxID_CANCEL, _L("Maybe later"), false);
    give.AddButton(wxID_APPLY, _L("I've already donated"), false);
    const int answer = give.ShowModal();
    if (answer == wxID_YES)
        wxLaunchDefaultBrowser(DONATION_PAGE);
    if (answer == wxID_YES || answer == wxID_APPLY) {
        set_donated_until(now + YEAR_SECONDS);
        set_config_number("elslicer_next_donation_ask", now + YEAR_SECONDS);
    } else
        set_config_number("elslicer_next_donation_ask", now + MONTH_SECONDS);
}

void donation_check()
{
    MainFrame *frame = wxGetApp().mainframe;
    if (frame == nullptr || !frame->IsShown() || !frame->IsActive())
        return;
    record_day_of_use();
    const long long now = (long long) std::time(nullptr), next = config_number("elslicer_next_donation_ask");
    // Never over another window that is waiting for an answer, nor in the middle of a drag.
    if (now < next || config_number("elslicer_use_days") < 3 || !frame->IsEnabled() || wxGetMouseState().ButtonIsDown(wxMOUSE_BTN_ANY))
        return;
    if (const long long until = donated_until(); now < until) {
        set_config_number("elslicer_next_donation_ask", until);
        return;
    }
    ask_about_donation();
}

} // namespace

void start_donation_prompt()
{
    MainFrame *frame = wxGetApp().mainframe;
    if (frame == nullptr)
        return;
    if (config_number("elslicer_next_donation_ask") == 0)
        set_config_number("elslicer_next_donation_ask", (long long) std::time(nullptr) + MONTH_SECONDS);
    // Slicing sessions run for days, so look again every few hours, and once soon after start-up.
    auto *timer = new wxTimer(frame);
    frame->Bind(wxEVT_TIMER, [timer](wxTimerEvent &event) {
        if (event.GetTimer().GetId() == timer->GetId()) donation_check(); else event.Skip();
    });
    timer->Start(4 * 3600 * 1000);
    auto *soon = new wxTimer(frame);
    frame->Bind(wxEVT_TIMER, [soon](wxTimerEvent &event) {
        if (event.GetTimer().GetId() == soon->GetId()) donation_check(); else event.Skip();
    });
    soon->StartOnce(90 * 1000);
    frame->Bind(wxEVT_ACTIVATE, [](wxActivateEvent &event) { if (event.GetActive()) record_day_of_use(); event.Skip(); });
}

void open_donation_page()
{
    wxLaunchDefaultBrowser(DONATION_PAGE);
}

}} // namespace Slic3r::GUI
