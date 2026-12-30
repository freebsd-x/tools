// xpkg new: a new app from one of the SDK's starter apps (sdk/xkit/template, the plain
// window "Hello"; sdk/xkit/template-canvas, "Board", which draws for itself;
// sdk/xgame/template, "Starfall", a game;
// sdk/x3d/template, "Gizmo", in 3D).
#pragma once

#include <cctype>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <string_view>

namespace xpkg_new {

namespace fs = std::filesystem;

// "" if `name` can be an app's: a letter first, then letters and digits, 32 at most. Else why not.
inline std::string whyNot(std::string_view name) {
    if (name.empty()) return "it has no name";
    if (name.size() > 32) return "the name is longer than 32 characters";
    if (!std::isalpha(static_cast<unsigned char>(name[0]))) return "the name must begin with a letter";
    for (const char c : name)
        if (!std::isalnum(static_cast<unsigned char>(c))) return "the name may have letters and digits only";
    return "";
}

inline std::string lowered(std::string_view s) {
    std::string out(s);
    for (char& c : out) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return out;
}

// `text` with the word `from` replaced by `to` wherever it stands as a word of its own
// (not inside "hello_world" or "Othello").
inline std::string wordReplaced(std::string_view text, std::string_view from, std::string_view to) {
    std::string out;
    const auto wordy = [](char c) { return std::isalnum(static_cast<unsigned char>(c)) || c == '_'; };
    for (size_t i = 0; i < text.size();) {
        if (text.substr(i, from.size()) == from && (i == 0 || !wordy(text[i - 1])) &&
            (i + from.size() >= text.size() || !wordy(text[i + from.size()]))) {
            out += to;
            i += from.size();
        } else {
            out += text[i++];
        }
    }
    return out;
}

// A starter's file as the new app's. `starter` is its name ("Hello"), `name` the new one.
// Its build files, manifest and notes say the new name throughout; its source keeps what it
// says and does, and only its window's title and first comment change.
inline std::string renamed(std::string_view text, const fs::path& file, std::string_view starter, std::string_view name) {
    const std::string low_from = lowered(starter), low_to = lowered(name);
    if (file.extension() == ".cc" || file.extension() == ".h") {
        std::string out(text);
        for (const std::string says : {"setTitle(\"", ".title = \""}) {
            const std::string title = says + std::string(starter) + "\"";
            if (const size_t at = out.find(title); at != std::string::npos) out.replace(at, title.size(), says + std::string(name) + "\"");
        }
        const std::string head = "// " + std::string(starter) + ":";
        if (out.rfind(head, 0) == 0) out.replace(0, head.size(), "// " + std::string(name) + ":");
        return out;
    }
    return wordReplaced(wordReplaced(text, starter, name), low_from, low_to);
}

// Makes the folder `to` (it mustn't be there) from the starter in `from`, whose bundle is
// <Starter>.xapp. "" if it went well; else what went wrong.
inline std::string make(const fs::path& from, const fs::path& to, std::string_view name) {
    if (const std::string why = whyNot(name); !why.empty()) return why;
    std::error_code ec;
    std::string starter;
    for (const auto& e : fs::directory_iterator(from, ec))
        if (e.is_directory() && e.path().extension() == ".xapp") starter = e.path().stem().string();
    if (starter.empty()) return "no starter app in " + from.string();
    if (fs::exists(to, ec)) return to.string() + " is there already";
    fs::create_directories(to, ec);
    if (ec) return "can't make " + to.string() + ": " + ec.message();
    for (auto it = fs::recursive_directory_iterator(from, ec); !ec && it != fs::recursive_directory_iterator(); it.increment(ec)) {
        const fs::path rel = fs::relative(it->path(), from, ec);
        const std::string first = rel.begin()->string();
        // What a build left in the starter isn't the new app's.
        if (first == "build" || (it->is_directory() && it->path().filename() == "bin" && rel.parent_path().extension() == ".xapp")) {
            it.disable_recursion_pending();
            continue;
        }
        fs::path out = to;
        for (const auto& part : rel) out /= part == starter + ".xapp" ? std::string(name) + ".xapp" : part.string();
        if (it->is_directory()) {
            fs::create_directories(out, ec);
        } else if (it->is_regular_file()) {
            const std::string ext = it->path().extension().string();
            const bool text = ext == ".cc" || ext == ".h" || ext == ".build" || ext == ".sh" || ext == ".md" || ext == ".json";
            if (text) {
                std::ifstream in(it->path(), std::ios::binary);
                std::stringstream all;
                all << in.rdbuf();
                std::ofstream f(out, std::ios::binary);
                f << renamed(all.str(), it->path(), starter, name);
                f.close();
                if (in.bad() || !f) return "can't write " + out.string() + " (is the disk full?)";
            } else {
                fs::copy_file(it->path(), out, ec);
            }
            fs::permissions(out, fs::status(it->path(), ec).permissions(), ec);     // (bundle.sh stays runnable)
        }
        if (ec) return "can't write " + out.string() + ": " + ec.message();
    }
    return ec ? "can't read " + from.string() + ": " + ec.message() : "";
}

}  // namespace xpkg_new
