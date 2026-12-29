// icon_gen — single source of truth for .xapp bundle metadata.
//
// Generates a CANONICAL manifest.json for every app bundle
// from one declarative table, plus the shell branding assets. Re-run after adding
// an app or changing its metadata so every bundle stays structurally consistent:
//   manifest schema {name, version, identifier, executable, icon, permissions,
//   mime_types}. The icons are drawn in icon_art.py.
//
// Build: ninja -C out icon_gen ; Run: LD_LIBRARY_PATH=./out ./out/icon_gen

#include <string>
#include <vector>
#include <iostream>
#include <fstream>
#include <filesystem>
#include <cctype>

namespace {

const std::string kUI      = "com.freebsdx.permission.UI";
const std::string kStorage = "com.freebsdx.permission.STORAGE_WRITE";
const std::string kPower   = "com.freebsdx.permission.POWER_READ";

// One app bundle. identifier = com.freebsdx.<id>, executable = bin/<id>.
struct App {
    std::string dir;          // bundle stem, e.g. "Settings" → apps/Settings.xapp
    std::string id;           // lowercase slug, e.g. "settings"
    std::string name;         // display name
    std::vector<std::string> permissions;
    std::vector<std::string> mime_types;
};


std::string jsonArray(const std::vector<std::string>& v) {
    if (v.empty()) return "[]";
    std::string s = "[\n";
    for (size_t i = 0; i < v.size(); ++i)
        s += "    \"" + v[i] + "\"" + (i + 1 < v.size() ? ",\n" : "\n");
    return s + "  ]";
}

void writeManifest(const App& a) {
    const std::string path = "apps/" + a.dir + ".xapp/manifest.json";
    std::ofstream f(path);
    if (!f) { std::cerr << "[icon_gen] cannot write " << path << "\n"; return; }
    f << "{\n"
      << "  \"name\": \"" << a.name << "\",\n"
      << "  \"version\": \"1.0.0\",\n"
      << "  \"identifier\": \"com.freebsdx." << a.id << "\",\n"
      << "  \"executable\": \"bin/" << a.id << "\",\n"
      << "  \"icon\": \"Resources/icon.svg\",\n"
      << "  \"permissions\": " << jsonArray(a.permissions) << ",\n"
      << "  \"mime_types\": " << jsonArray(a.mime_types) << "\n"
      << "}\n";
    std::cout << "[icon_gen] manifest " << path << "\n";
}

void writeImage(const std::string& path, uint32_t w, uint32_t h, const std::string& content) {
    std::ofstream f(path);
    if (!f) return;
    f << "<svg width=\"" << w << "\" height=\"" << h << "\" viewBox=\"0 0 " << w << " " << h
      << "\" xmlns=\"http://www.w3.org/2000/svg\">\n" << content << "</svg>\n";
    std::cout << "[icon_gen] asset    " << path << "\n";
}

}  // namespace

int main() {
    // ── App bundle table (keep alphabetical). ────
    const std::vector<App> apps = {
        {"AppManager",  "appmanager",  "App Manager", {kUI}, {}},
        {"Archive",     "archive",     "Archive", {kUI, kStorage}, {"application/zip","application/x-tar","application/gzip"}},
        {"Browser",     "browser",     "Web Browser", {kUI}, {"text/html"}},
        {"Calculator",  "calculator",  "Calculator", {kUI}, {}},
        {"Calendar",    "calendar",    "Calendar", {kUI}, {}},
        {"Camera",      "camera",      "Camera", {kUI}, {}},
        {"Clock",       "clock",       "Clock", {kUI}, {}},
        {"Code",        "code",        "Code", {kUI}, {}},
        {"ColorPicker", "colorpicker", "Color Picker", {kUI}, {}},
        {"Contacts",    "contacts",    "Contacts", {kUI}, {}},
        {"DemoApp",     "demoapp",     "DemoApp", {kUI}, {}},
        {"DiskManager", "diskmanager", "Disk Manager", {kUI, kStorage}, {}},
        {"Files",       "files",       "Files", {kUI, kStorage}, {}},
        {"FontManager", "fontmanager", "Font Manager", {kUI}, {}},
        {"GpuDemo",     "gpudemo",     "GPU Demo", {kUI}, {}},
        {"ImageViewer", "imageviewer", "Image Viewer", {kUI}, {"image/png","image/jpeg","image/gif","image/webp","image/svg+xml","image/bmp"}},
        {"Mail",        "mail",        "Mail", {kUI}, {}},
        {"Maps",        "maps",        "Maps", {kUI}, {}},
        {"MusicPlayer", "musicplayer", "Music", {kUI}, {"audio/mpeg","audio/flac","audio/wav","audio/ogg"}},
        {"Notes",       "notes",       "Notes", {kUI}, {}},
        {"PDFViewer",   "pdfviewer",   "PDF Viewer", {kUI}, {"application/pdf"}},
        {"Scene3D",     "scene3d",     "3D Demo", {kUI}, {}},
        {"Settings",    "settings",    "System Settings", {kUI, kPower}, {}},
        {"TaskManager", "taskmanager", "Task Manager", {kUI}, {}},
        {"Terminal",    "terminal",    "Terminal", {kUI}, {"application/x-sh","text/x-shellscript"}},
        {"TextEditor",  "texteditor",  "Text Editor", {kUI},
            {"text/plain","text/markdown","text/html","text/css","text/javascript","text/x-c++","text/x-c","text/x-python","text/x-rust","text/x-go","application/json","application/xml","application/x-sh"}},
        {"VideoPlayer", "videoplayer", "Video", {kUI}, {"video/mp4","video/x-matroska","video/webm"}},
        {"Welcome",     "welcome",     "Welcome", {kUI}, {}},
        {"Weather",     "weather",     "Weather", {kUI}, {}},
    };

    for (const auto& a : apps) {
        std::filesystem::create_directories("apps/" + a.dir + ".xapp/Resources");
        writeManifest(a);
    }

    // ── Shell branding assets ────────────────────────────────────────────────────
    std::filesystem::create_directories("core/shell/Resources/Branding");
    std::string x_logo =
        "  <defs>\n"
        "    <linearGradient id=\"xgrad\" x1=\"0%\" y1=\"0%\" x2=\"100%\" y2=\"100%\">\n"
        "      <stop offset=\"0%\" style=\"stop-color:#ffffff;stop-opacity:1\" />\n"
        "      <stop offset=\"100%\" style=\"stop-color:#0078d7;stop-opacity:1\" />\n"
        "    </linearGradient>\n"
        "  </defs>\n"
        "  <path d=\"M20 20 L80 80 M80 20 L20 80\" stroke=\"url(#xgrad)\" stroke-width=\"12\" stroke-linecap=\"round\" />\n";
    writeImage("core/shell/Resources/Branding/logo_x.svg", 100, 100, x_logo);
    writeImage("core/shell/Resources/Branding/wallpaper.svg", 1920, 1080,
        "  <defs>\n"
        "    <linearGradient id=\"wp\" x1=\"0%\" y1=\"0%\" x2=\"100%\" y2=\"100%\">\n"
        "      <stop offset=\"0%\" style=\"stop-color:#0a2a5e;stop-opacity:1\" />\n"
        "      <stop offset=\"55%\" style=\"stop-color:#123a7a;stop-opacity:1\" />\n"
        "      <stop offset=\"100%\" style=\"stop-color:#081634;stop-opacity:1\" />\n"
        "    </linearGradient>\n"
        "  </defs>\n"
        "  <rect width=\"1920\" height=\"1080\" fill=\"url(#wp)\" />\n"
        "  <circle cx=\"1500\" cy=\"240\" r=\"520\" fill=\"#2f6fc0\" fill-opacity=\"0.20\" />\n"
        "  <circle cx=\"300\" cy=\"900\" r=\"460\" fill=\"#4a3f9c\" fill-opacity=\"0.18\" />\n");
    writeImage("core/shell/Resources/Branding/lockscreen.svg", 1920, 1080,
        "  <rect width=\"1920\" height=\"1080\" fill=\"#010204\" />\n"
        "  <g transform=\"translate(860, 440) scale(2)\">\n" + x_logo + "  </g>\n");

    std::cout << "[icon_gen] done: " << apps.size() << " bundles.\n";
    return 0;
}
