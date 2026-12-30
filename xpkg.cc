#include "shared/app_data.h"
#include "shared/logger.h"
#include "xshell/app_discovery.h"
#include <iostream>
#include <filesystem>
#include <fstream>
#include <vector>
#include <string>
#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <cstring>
#include <unistd.h>
#include <iomanip>
#include <fcntl.h>
#include <spawn.h>
#include <sys/sysctl.h>
#include <sys/types.h>
#include <sys/wait.h>

#include "xpkg_new.h"

extern char** environ;

namespace fs = std::filesystem;
using namespace fbx::xshell;

// Run a program with these arguments: no shell in between, so what a file name
// or a catalog entry holds can't turn into a command. quiet: its output goes
// nowhere. Its exit status; -1 if it couldn't be started.
static int run(const std::vector<std::string>& args, bool quiet = false) {
    std::vector<char*> argv;
    for (const auto& a : args) argv.push_back(const_cast<char*>(a.c_str()));
    argv.push_back(nullptr);
    posix_spawn_file_actions_t fa;
    posix_spawn_file_actions_init(&fa);
    if (quiet) {
        posix_spawn_file_actions_addopen(&fa, 1, "/dev/null", O_WRONLY, 0);
        posix_spawn_file_actions_addopen(&fa, 2, "/dev/null", O_WRONLY, 0);
    }
    pid_t pid = -1;
    const int rc = posix_spawnp(&pid, argv[0], &fa, nullptr, argv.data(), environ);
    posix_spawn_file_actions_destroy(&fa);
    if (rc != 0) return -1;
    int status = 0;
    while (::waitpid(pid, &status, 0) < 0)
        if (errno != EINTR) return -1;
    return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
}

// Download url to path (fetch(1), else curl); true if it arrived.
static bool download(const std::string& url, const fs::path& path) {
    if (run({"fetch", "-q", "-o", path.string(), url}, true) == 0 && fs::exists(path)) return true;
    return run({"curl", "-fsSL", "-o", path.string(), url}, true) == 0 && fs::exists(path);
}

// A private temporary folder, removed when this goes.
struct TempDir {
    fs::path path;
    TempDir() {
        std::string t = (fs::temp_directory_path() / "xpkg-XXXXXX").string();
        if (::mkdtemp(t.data())) path = t;
    }
    ~TempDir() { std::error_code ec; if (!path.empty()) fs::remove_all(path, ec); }
    explicit operator bool() const { return !path.empty(); }
};

static void print_usage() {
    std::cout << "FreeBSD-X Package Manager (xpkg) v1.3\n";
    std::cout << "Usage: xpkg [command] [args]\n\n";
    std::cout << "Commands:\n";
    std::cout << "  list                       List all installed .xapp bundles\n";
    std::cout << "  install <path>             Install a .xapp directory or .xpkg archive\n";
    std::cout << "  uninstall <id>             Uninstall an app by identifier\n";
    std::cout << "  pack <dir> [out]           Pack a .xapp directory into a .xpkg archive\n";
    std::cout << "  new <Name> [--canvas|--game|--3d] [dir]\n";
    std::cout << "                             Start a new app from one of the SDK's starters: a plain\n";
    std::cout << "                             window, one that draws for itself, a small game,\n";
    std::cout << "                             or a scene in 3D\n";
    std::cout << "  info <id|path>             Show details for an installed app or .xpkg\n";
    std::cout << "  search <query>             Search installed apps by name or identifier\n";
    std::cout << "  update                     Download the remote package catalog\n";
    std::cout << "  remote-list                List packages available in the remote catalog\n";
    std::cout << "  remote-search <query>      Search the remote catalog by name or description\n";
    std::cout << "  install-remote <id>        Download and install a package from the catalog\n";
    std::cout << "\nPackage Signing:\n";
    std::cout << "  sign <pkg> <secret.key>    Sign a .xpkg file with minisign (creates .minisig)\n";
    std::cout << "  verify <pkg>               Verify a .xpkg signature against the trust store\n";
    std::cout << "  trust <pubkey>             Add a public key to the trust store\n";
    std::cout << "  untrust <fingerprint>      Remove a key from the trust store by fingerprint\n";
    std::cout << "  signing-policy [on|off]    Show or set the require-signed policy\n";
}

// Minimal JSON value extractor (no dependencies).
static std::string json_value(const std::string& json, const std::string& key) {
    std::string k = "\"" + key + "\":";
    size_t pos = json.find(k);
    if (pos == std::string::npos) return "";
    size_t s = json.find_first_not_of(" \t\r\n", pos + k.size());
    if (s == std::string::npos) return "";
    if (json[s] != '"')                      // a number, or true: as it's written (not the next text along)
        return json.substr(s, json.find_first_of(",}] \t\r\n", s) - s);
    size_t e = json.find('"', s + 1);
    if (e == std::string::npos) return "";
    return json.substr(s + 1, e - s - 1);
}

static std::string read_file(const fs::path& p) {
    std::ifstream f(p);
    if (!f) return {};
    return {std::istreambuf_iterator<char>(f), {}};
}

// Read manifest.json from a .xapp directory.
static bool read_manifest(const fs::path& bundle, std::string& name, std::string& id,
                           std::string& version, std::string& exec) {
    std::string content = read_file(bundle / "manifest.json");
    if (content.empty()) return false;
    name    = json_value(content, "name");
    id      = json_value(content, "identifier");
    version = json_value(content, "version");
    exec    = json_value(content, "executable");
    return !name.empty() && !id.empty();
}

// ─── Remote catalog helpers ───────────────────────────────────────────────────

static constexpr const char* kCatalogUrl = "https://pkg.freebsd-x.org/catalog.json";

// (The desktop's own: it moved from the home folder, and one kept there was taken away the next
// time the desktop started.)
static fs::path catalog_cache_path() {
    return fbx::shared::appdata::cache(fbx::shared::appdata::kDesktop, "catalog.json");
}

struct RemoteEntry {
    std::string identifier, name, version, category, description, download_url;
    uint32_t size_kb{0};
};

static std::vector<RemoteEntry> load_catalog() {
    std::vector<RemoteEntry> entries;
    auto path = catalog_cache_path();
    if (!fs::exists(path)) return entries;
    auto json = read_file(path);
    if (json.empty()) return entries;

    std::string key = "\"packages\"";
    size_t arr_pos = json.find('[', json.find(key));
    if (arr_pos == std::string::npos) return entries;
    size_t arr_end = json.rfind(']');

    size_t i = arr_pos + 1;
    while (i < arr_end) {
        size_t obj_start = json.find('{', i);
        if (obj_start > arr_end || obj_start == std::string::npos) break;
        size_t obj_end = json.find('}', obj_start);
        if (obj_end == std::string::npos) break;
        std::string obj = json.substr(obj_start, obj_end - obj_start + 1);
        RemoteEntry e;
        e.identifier   = json_value(obj, "identifier");
        e.name         = json_value(obj, "name");
        e.version      = json_value(obj, "version");
        e.category     = json_value(obj, "category");
        e.description  = json_value(obj, "description");
        e.download_url = json_value(obj, "download_url");
        e.size_kb = static_cast<uint32_t>(std::strtoul(json_value(obj, "size_kb").c_str(), nullptr, 10));   // (no number: 0)
        if (!e.identifier.empty()) entries.push_back(std::move(e));
        i = obj_end + 1;
    }
    return entries;
}

// ─── Package signing helpers ──────────────────────────────────────────────────

// The desktop's own (PkgSigningService): what App Manager trusts and requires holds here too.
// (It moved from ~/.freebsdx-pkg-trust, which was still looked in here: an unsigned package was
// installed though App Manager required a signature.)
static fs::path trust_dir() {
    return fbx::shared::appdata::desktop("package-trust");
}

static fs::path keys_dir() {
    return trust_dir() / "keys";
}

// Parse label from a minisign .pub or GPG .asc key file.
static std::string key_label(const fs::path& p) {
    std::ifstream f(p);
    if (!f) return p.stem().string();
    std::string line;
    std::getline(f, line);
    const char* pfx = "untrusted comment: ";
    if (line.size() > std::strlen(pfx) &&
        line.compare(0, std::strlen(pfx), pfx) == 0)
        return line.substr(std::strlen(pfx));
    if (line.find("-----BEGIN PGP") != std::string::npos)
        return p.stem().string() + " (GPG)";
    return p.stem().string();
}

// What a key goes by: a file "<number>_<name>.asc" by its number, a minisign one by the first 16
// letters and digits of the key, as App Manager shows it.
static std::string key_fingerprint(const fs::path& p) {
    const std::string stem = p.stem().string();
    if (p.extension() == ".asc") return stem.substr(0, stem.find('_'));
    std::ifstream f(p);
    std::string line, id;
    std::getline(f, line);
    std::getline(f, line);
    for (const char c : line)
        if (id.size() < 16 && std::isalnum(static_cast<unsigned char>(c))) id += c;
    return id.empty() ? stem : id;
}

// A package's GPG signature is by one of the keys imported here, and not by just any in the
// person's own keyring: a key removed here was trusted still, as it was in that one too, and so
// was anyone they had ever written to.
static bool gpgTrusted(const fs::path& keys, const std::string& sig, const std::string& pkg) {
    std::error_code ec;
    std::string at = (fs::temp_directory_path(ec) / "fbx-keys-XXXXXX").string();
    if (ec || !::mkdtemp(at.data())) return false;
    const std::string ring = at + "/key.gpg";
    bool good = false;
    for (fs::directory_iterator it(keys, ec), end; !ec && !good && it != end; it.increment(ec)) {
        std::error_code no;
        if (!it->is_regular_file(no) || it->path().extension() != ".asc") continue;
        // (As text, or as it is already: gpgv takes only the latter.)
        std::string first;
        { std::ifstream f(it->path()); std::getline(f, first); }
        const bool text = first.rfind("-----BEGIN", 0) == 0;
        fs::remove(ring, no);
        if (text ? run({"gpg", "--quiet", "--batch", "--yes", "--dearmor", "-o", ring, "--", it->path().string()}, true) != 0
                 : !fs::copy_file(it->path(), ring, no)) continue;
        good = run({"gpgv", "--quiet", "--keyring", ring, "--", sig, pkg}, true) == 0;
    }
    fs::remove_all(at, ec);
    return good;
}

// Verify pkg against trusted keys in trust store.
// Returns {ok, message}.
static std::pair<bool,std::string> cli_verify(const fs::path& pkg) {
    std::string ms = pkg.string() + ".minisig";
    std::string gs = pkg.string() + ".sig";
    bool has_ms = fs::exists(ms);
    bool has_gs = !has_ms && fs::exists(gs);

    if (!has_ms && !has_gs)
        return {false, "no signature sidecar (.minisig or .sig)"};

    fs::path kdir = keys_dir();
    if (has_ms) {
        if (!fs::exists(kdir)) return {false, "trust store is empty"};
        bool found = false;
        for (const auto& e : fs::directory_iterator(kdir)) {
            if (!e.is_regular_file() || e.path().extension() != ".pub") continue;
            if (run({"minisign", "-V", "-q", "-p", e.path().string(),
                     "-m", pkg.string(), "-x", ms}, true) == 0)
                return {true, "verified by key: " + key_label(e.path())};
            found = true; // at least one key was tried
        }
        (void)found;
        return {false, "signature not trusted by any key in the trust store"};
    }

    // GPG
    return gpgTrusted(kdir, gs, pkg.string())
           ? std::make_pair(true, std::string("verified via GPG"))
           : std::make_pair(false, std::string("GPG signature not trusted by any key in the trust store"));
}

// The require-signed policy (xpkg signing-policy on|off).
static bool require_signed() {
    std::ifstream f(trust_dir() / "policy");
    std::string line;
    while (std::getline(f, line))
        if (line.rfind("require_signed=", 0) == 0) return line.substr(15) == "1";
    return false;
}

// A path as given, without the "/" the shell's completion ends a folder with (its name then
// was empty, and "Foo.xapp/" no .xapp).
static fs::path given(std::string p) {
    while (p.size() > 1 && p.back() == '/') p.pop_back();
    return p;
}

// Where an install goes: as root, the system's apps folder next to the installed
// binaries; otherwise the user's own (~/.local/share/freebsdx/apps), which the
// shell reads beside it. The shell finds apps when it starts.
static fs::path install_root() {
    if (::geteuid() == 0) return AppDiscoveryService::appsFolders().front();
    const char* data = std::getenv("XDG_DATA_HOME");
    const char* home = std::getenv("HOME");
    if (data && *data) return fs::path(data) / "freebsdx" / "apps";
    return fs::path(home ? home : ".") / ".local" / "share" / "freebsdx" / "apps";
}

// Where a starter app of the SDK is: beside an installed xpkg (<prefix>/share/freebsdx/sdk),
// in $FBX_SDK_DIR, or in the source tree this is run from. Empty: nowhere.
static fs::path starter_dir(const std::string& which) {
    std::vector<fs::path> tries;
    if (const char* sdk = std::getenv("FBX_SDK_DIR"); sdk && *sdk) tries.emplace_back(fs::path(sdk) / which);
    std::error_code ec;
    char exe[1024] = {};
    size_t len = sizeof(exe) - 1;
    const int mib[4] = {CTL_KERN, KERN_PROC, KERN_PROC_PATHNAME, -1};
    if (::sysctl(mib, 4, exe, &len, nullptr, 0) == 0 && exe[0]) tries.emplace_back(fs::path(exe).parent_path().parent_path() / "share" / "freebsdx" / "sdk" / which);
    tries.emplace_back(fs::path("/usr/local/share/freebsdx/sdk") / which);
    tries.emplace_back(fs::path("sdk/xkit") / which);
    if (which == "template-game") tries.emplace_back("sdk/xgame/template");
    if (which == "template-3d") tries.emplace_back("sdk/x3d/template");
    for (const auto& t : tries)
        if (fs::is_directory(t, ec)) return t;
    return {};
}

// Every apps folder: the shell's, and the user's own even before the shell has
// seen it.
static std::vector<fs::path> all_roots() {
    std::vector<fs::path> roots;
    for (const auto& f : AppDiscoveryService::appsFolders()) roots.emplace_back(f);
    const fs::path mine = install_root();
    std::error_code ec;
    if (fs::exists(mine, ec) &&
        std::none_of(roots.begin(), roots.end(), [&](const fs::path& r) { return fs::equivalent(r, mine, ec); }))
        roots.push_back(mine);
    return roots;
}

// A source tree's apps: a bundle that is a checkout (it holds .git), or an apps
// folder that is in one or holds one. xpkg never installs into, replaces or
// removes those. (Only these two levels: a home folder kept in git is fine.)
static bool is_checkout(const fs::path& bundle) {
    std::error_code ec;
    return fs::exists(bundle / ".git", ec);
}
static bool in_source_tree(const fs::path& apps_root) {
    std::error_code ec;
    const fs::path abs = fs::absolute(apps_root, ec).lexically_normal();
    if (fs::exists(abs / ".git", ec) || fs::exists(abs.parent_path() / ".git", ec)) return true;
    // A workspace whose apps are each their own repository (apps/Notes.xapp/.git).
    for (fs::directory_iterator it(abs, ec), end; !ec && it != end; it.increment(ec))
        if (is_checkout(it->path())) return true;
    return false;
}

static std::vector<AppMetadata> installed_apps() {
    std::vector<AppMetadata> apps;
    for (const auto& r : all_roots()) {
        auto found = AppDiscoveryService::discoverApps(r.string());
        apps.insert(apps.end(), found.begin(), found.end());
    }
    return apps;
}

// Install a .xapp folder or a .xpkg archive into the apps folder. An archive is
// checked against the signing policy first. 0 when installed.
static int install_from(const fs::path& src) {
    TempDir tmp;
    fs::path bundle;
    if (src.extension() == ".xpkg") {
        if (!fs::is_regular_file(src)) { std::cerr << "Error: file not found: " << src << "\n"; return 1; }
        if (require_signed()) {
            auto [ok, msg] = cli_verify(src);
            if (!ok) {
                std::cerr << "Error: " << src.filename().string() << " isn't signed by a trusted key ("
                          << msg << "), and signing-policy is on\n";
                return 1;
            }
            std::cout << "Signature: " << msg << "\n";
        }
        if (!tmp) { std::cerr << "Error: could not create a temporary folder\n"; return 1; }
        // bsdtar refuses absolute paths and ".." in an archive by default.
        if (run({"tar", "-xzf", src.string(), "-C", tmp.path.string()}) != 0) {
            std::cerr << "Error: extraction failed\n"; return 1;
        }
        for (const auto& e : fs::directory_iterator(tmp.path))
            if (e.is_directory() && e.path().extension() == ".xapp") { bundle = e.path(); break; }
        if (bundle.empty()) { std::cerr << "Error: no .xapp bundle found inside archive\n"; return 1; }
    } else if (fs::is_directory(src) && src.extension() == ".xapp") {
        bundle = src;
    } else {
        std::cerr << "Error: source must be a .xpkg file or .xapp directory\n";
        return 1;
    }

    std::string name, id, version, exec;
    if (!read_manifest(bundle, name, id, version, exec)) {
        std::cerr << "Error: invalid or missing manifest.json in " << bundle.filename().string()
                  << " (it needs \"name\" and \"identifier\")\n";
        return 1;
    }
    // A link in a bundle could point anywhere once it is installed.
    for (const auto& e : fs::recursive_directory_iterator(bundle))
        if (e.is_symlink()) {
            std::cerr << "Error: the bundle holds a symbolic link (" << e.path().lexically_relative(bundle).string()
                      << "); bundles may hold only files and folders\n";
            return 1;
        }
    if (exec.empty() || !fs::is_regular_file(bundle / exec))
        std::cerr << "Warning: \"executable\" (" << exec << ") isn't a file in the bundle: the launcher won't list it\n";

    const fs::path root = install_root();
    if (in_source_tree(root)) {
        std::cerr << "Error: " << fs::absolute(root).lexically_normal().string()
                  << " is in a source tree: xpkg won't install into it\n";
        return 1;
    }
    std::error_code ec;
    fs::create_directories(root, ec);
    const fs::path dest = root / bundle.filename();
    // All there before the old one goes: with a full disk, what was installed stays.
    const fs::path made = root / ("." + bundle.filename().string() + ".new");
    try {
        if (fs::equivalent(bundle, dest, ec)) { std::cout << "It is installed there already\n"; return 0; }
        fs::remove_all(made);
        fs::copy(bundle, made, fs::copy_options::recursive);
        if (fs::exists(dest)) {
            if (is_checkout(dest)) {
                std::cerr << "Error: " << dest.string() << " is a source checkout (it holds .git); not replacing it\n";
                fs::remove_all(made, ec);
                return 1;
            }
            std::string was_name, was_id, was_version, was_exec;
            if (read_manifest(dest, was_name, was_id, was_version, was_exec) && was_id != id) {
                std::cerr << "Error: " << dest.string() << " is another app, " << was_name << " (" << was_id << "); not replacing it\n";
                fs::remove_all(made, ec);
                return 1;
            }
            std::cout << "Updating " << name << "…\n";
            fs::remove_all(dest);
        } else {
            std::cout << "Installing " << name << " v" << version << "…\n";
        }
        fs::rename(made, dest);
    } catch (const std::exception& ex) {
        fs::remove_all(made, ec);
        std::cerr << "Error: " << ex.what() << "\n"; return 1;
    }
    std::cout << "Done → " << dest.string() << "\n"
              << "It appears in the launcher when the desktop next starts (xsession restart).\n";
    return 0;
}

int main(int argc, char* argv[]) {
    fbx::shared::Logger::init("xpkg");

    if (argc < 2) { print_usage(); return 0; }

    std::string command = argv[1];

    // ── list ─────────────────────────────────────────────────────────────────
    if (command == "list") {
        auto apps = installed_apps();
        if (apps.empty()) {
            std::cout << "No apps installed\n";
            return 0;
        }
        std::cout << "Installed apps:\n";
        for (const auto& app : apps) {
            std::cout << "  " << app.name
                      << " [" << app.identifier << "]"
                      << " v" << app.version << "  " << app.bundle_path << "\n";
        }
    }

    // ── install ───────────────────────────────────────────────────────────────
    else if (command == "install") {
        if (argc < 3) { std::cerr << "Error: missing path\n"; return 1; }
        return install_from(given(argv[2]));
    }

    // ── uninstall ─────────────────────────────────────────────────────────────
    else if (command == "uninstall") {
        if (argc < 3) { std::cerr << "Error: missing identifier\n"; return 1; }
        // Only where xpkg installs (the user's folder, or the system's as root),
        // never another apps folder it can see, such as a source tree's ./apps.
        std::string target_id = argv[2];
        const fs::path root = install_root();
        const fs::path root_abs = fs::absolute(root).lexically_normal();
        std::error_code ec;
        const auto mine = fs::exists(root, ec) && !in_source_tree(root)
                              ? AppDiscoveryService::discoverApps(root.string()) : std::vector<AppMetadata>{};
        bool found = false;
        for (const auto& app : mine) {
            if (app.identifier != target_id) continue;
            const fs::path bundle = fs::absolute(app.bundle_path).lexically_normal();
            if (fs::is_symlink(app.bundle_path, ec) || bundle.parent_path() != root_abs ||
                bundle.extension() != ".xapp" || is_checkout(bundle)) {
                std::cerr << "Error: " << bundle.string() << " isn't an installed app bundle: not removed\n";
                return 1;
            }
            std::cout << "Removing " << app.name << " (" << bundle.string() << ")…\n";
            try {
                fs::remove_all(bundle);
            } catch (const std::exception& ex) {
                std::cerr << "Error: " << ex.what() << " (a system app needs root)\n"; return 1;
            }
            std::cout << "Done.\n";
            found = true;
            break;
        }
        if (!found) {
            for (const auto& app : installed_apps())   // the desktop sees it elsewhere
                if (app.identifier == target_id) {
                    std::cerr << "Error: " << app.name << " is in "
                              << fs::absolute(app.bundle_path).lexically_normal().string()
                              << ", not in the folder xpkg installs to (" << root_abs.string() << "): not removed"
                              << (::geteuid() != 0 && !is_checkout(app.bundle_path) &&
                                          !in_source_tree(fs::path(app.bundle_path).parent_path())
                                      ? " (a system app needs root)" : "") << "\n";
                    return 1;
                }
            std::cerr << "Error: no app with identifier '" << target_id << "'\n";
            return 1;
        }
    }

    // ── pack ──────────────────────────────────────────────────────────────────
    else if (command == "new") {
        std::string name, dir;
        std::string starter = "template";
        for (int i = 2; i < argc; ++i) {
            const std::string a = argv[i];
            if (a == "--canvas" || a == "--game" || a == "--3d") starter = "template-" + a.substr(2);
            else if (name.empty()) name = a;
            else if (dir.empty()) dir = a;
            else { std::cerr << "Usage: xpkg new <Name> [--canvas|--game|--3d] [dir]\n"; return 1; }
        }
        if (name.empty()) { std::cerr << "Usage: xpkg new <Name> [--canvas|--game|--3d] [dir]\n"; return 1; }
        if (const std::string wrong = xpkg_new::whyNot(name); !wrong.empty()) {
            std::cerr << "xpkg new: " << wrong << "\n";
            return 1;
        }
        const fs::path to = dir.empty() ? fs::path(xpkg_new::lowered(name)) : fs::path(dir);
        const fs::path from = starter_dir(starter);
        if (from.empty()) {
            std::cerr << "xpkg new: the SDK's starter isn't installed (share/freebsdx/sdk/" << starter << ")\n";
            return 1;
        }
        if (const std::string wrong = xpkg_new::make(from, to, name); !wrong.empty()) {
            std::cerr << "xpkg new: " << wrong << "\n";
            return 1;
        }
        std::cout << name << " is in " << to.string() << ". Next:\n"
                  << "  cd " << to.string() << "\n"
                  << "  meson setup build && ninja -C build\n"
                  << "  ./build/" << xpkg_new::lowered(name) << "      (in the Terminal on the desktop)\n"
                  << "  ./bundle.sh          (installs it for you)\n";
    }
    else if (command == "pack") {
        if (argc < 3) { std::cerr << "Error: missing .xapp directory\n"; return 1; }
        const fs::path src = given(argv[2]);
        if (!fs::is_directory(src) || src.extension() != ".xapp") {
            std::cerr << "Error: source must be a .xapp directory\n"; return 1;
        }

        std::string name, id, version, exec;
        if (!read_manifest(src, name, id, version, exec)) {
            std::cerr << "Error: invalid or missing manifest.json\n"; return 1;
        }

        // Determine output archive name
        std::string out_name;
        if (argc >= 4) {
            out_name = argv[3];
        } else {
            // e.g. TextEditor.xapp → TextEditor-1.0.0.xpkg
            std::string stem = src.stem().string();
            out_name = stem + "-" + version + ".xpkg";
        }

        // tar -czf output.xpkg -C <parent> <dirname>
        fs::path parent = src.parent_path().empty() ? "." : src.parent_path();
        std::cout << "Packing " << name << " v" << version << " → " << out_name << "\n";
        if (run({"tar", "-czf", out_name, "-C", parent.string(), src.filename().string()}) != 0) {
            std::cerr << "Error: tar failed\n"; return 1;
        }
        std::cout << "Done.\n";
    }

    // ── info ──────────────────────────────────────────────────────────────────
    else if (command == "info") {
        if (argc < 3) { std::cerr << "Error: missing identifier or path\n"; return 1; }
        std::string arg = argv[2];

        // Could be a path to a .xapp dir or .xpkg file, or an installed identifier
        const fs::path p = given(arg);
        std::string name, id, version, exec;
        bool found = false;

        if (p.extension() == ".xpkg" && fs::exists(p)) {
            // Extract just the manifest
            TempDir tmp;
            if (!tmp) { std::cerr << "Error: temp dir failed\n"; return 1; }
            (void)run({"tar", "-xzf", p.string(), "-C", tmp.path.string(), "--include=*/manifest.json"}, true);
            for (const auto& e : fs::directory_iterator(tmp.path)) {
                if (e.is_directory() && e.path().extension() == ".xapp") {
                    found = read_manifest(e.path(), name, id, version, exec); break;
                }
            }
        } else if (fs::is_directory(p) && p.extension() == ".xapp") {
            found = read_manifest(p, name, id, version, exec);
        } else {
            // Search by identifier in installed apps
            for (const auto& app : installed_apps()) {
                if (app.identifier == arg) {
                    name = app.name; id = app.identifier;
                    version = app.version; exec = app.executable_path;
                    found = true; break;
                }
            }
        }

        if (!found) {
            std::cerr << "Error: app not found: " << arg << "\n"; return 1;
        }
        std::cout << "Name:       " << name    << "\n"
                  << "Identifier: " << id      << "\n"
                  << "Version:    " << version << "\n"
                  << "Executable: " << exec    << "\n";
    }

    // ── search ────────────────────────────────────────────────────────────────
    else if (command == "search") {
        if (argc < 3) { std::cerr << "Error: missing search query\n"; return 1; }
        std::string query = argv[2];
        // case-insensitive: lower-case both sides
        std::string query_lower = query;
        std::transform(query_lower.begin(), query_lower.end(),
                       query_lower.begin(), ::tolower);

        auto apps = installed_apps();
        bool any = false;
        for (const auto& app : apps) {
            std::string name_lower = app.name;
            std::string id_lower   = app.identifier;
            std::transform(name_lower.begin(), name_lower.end(), name_lower.begin(), ::tolower);
            std::transform(id_lower.begin(),   id_lower.end(),   id_lower.begin(),   ::tolower);
            if (name_lower.find(query_lower) != std::string::npos ||
                id_lower.find(query_lower)   != std::string::npos) {
                std::cout << "  " << app.name
                          << " [" << app.identifier << "]"
                          << " v" << app.version << "\n";
                any = true;
            }
        }
        if (!any) std::cout << "No matching apps found for '" << query << "'\n";
    }

    // ── update ────────────────────────────────────────────────────────────────
    else if (command == "update") {
        auto cache = catalog_cache_path();
        std::cout << "Fetching catalog from " << kCatalogUrl << "...\n";
        const fs::path part = cache.string() + ".part";
        std::error_code ec;
        if (download(kCatalogUrl, part) && (fs::rename(part, cache, ec), !ec)) {
            auto entries = load_catalog();
            std::cout << "Catalog updated: " << entries.size() << " packages available.\n";
            return 0;
        } else {
            std::cerr << "Failed to fetch catalog.\n";
            return 1;
        }
    }

    // ── remote-list ───────────────────────────────────────────────────────────
    else if (command == "remote-list") {
        auto entries = load_catalog();
        if (entries.empty()) {
            std::cout << "Catalog empty or not downloaded. Run: xpkg update\n";
            return 0;
        }
        std::cout << std::left
                  << std::setw(36) << "IDENTIFIER"
                  << std::setw(12) << "VERSION"
                  << std::setw(16) << "CATEGORY"
                  << "NAME\n";
        std::cout << std::string(80, '-') << "\n";
        for (const auto& e : entries) {
            std::cout << std::setw(36) << e.identifier
                      << std::setw(12) << e.version
                      << std::setw(16) << e.category
                      << e.name << "\n";
        }
        return 0;
    }

    // ── remote-search ─────────────────────────────────────────────────────────
    else if (command == "remote-search") {
        if (argc < 3) { std::cerr << "Usage: xpkg remote-search <query>\n"; return 1; }
        std::string q = argv[2];
        std::string ql = q;
        std::transform(ql.begin(), ql.end(), ql.begin(), ::tolower);

        auto entries = load_catalog();
        bool found = false;
        for (const auto& e : entries) {
            std::string nl = e.name, dl = e.description, il = e.identifier;
            std::transform(nl.begin(), nl.end(), nl.begin(), ::tolower);
            std::transform(dl.begin(), dl.end(), dl.begin(), ::tolower);
            std::transform(il.begin(), il.end(), il.begin(), ::tolower);
            if (nl.find(ql) != std::string::npos ||
                dl.find(ql) != std::string::npos ||
                il.find(ql) != std::string::npos) {
                std::cout << e.identifier << "  v" << e.version << "  [" << e.category << "]\n";
                std::cout << "  " << e.name << "\n";
                if (!e.description.empty())
                    std::cout << "  " << e.description << "\n";
                if (e.size_kb > 0)
                    std::cout << "  Size: " << e.size_kb << " KB\n";
                std::cout << "\n";
                found = true;
            }
        }
        if (!found) std::cout << "No packages matching '" << q << "'.\n";
        return 0;
    }

    // ── install-remote ────────────────────────────────────────────────────────
    else if (command == "install-remote") {
        if (argc < 3) { std::cerr << "Usage: xpkg install-remote <identifier>\n"; return 1; }
        std::string target_id = argv[2];

        auto entries = load_catalog();
        const RemoteEntry* found = nullptr;
        for (const auto& e : entries)
            if (e.identifier == target_id) { found = &e; break; }

        if (!found) {
            std::cerr << "Package '" << target_id << "' not found in catalog. Run: xpkg update\n";
            return 1;
        }

        std::cout << "Downloading " << found->name << " v" << found->version
                  << " (" << found->size_kb << " KB)...\n";

        const std::string& url = found->download_url;
        if (url.rfind("https://", 0) != 0) {
            std::cerr << "Refusing a download that isn't https: " << url << "\n"; return 1;
        }
        TempDir tmp;
        if (!tmp) { std::cerr << "Error: temp dir failed\n"; return 1; }
        // (The file's name is ours, not the catalog's.)
        const fs::path pkg = tmp.path / "download.xpkg";
        if (!download(url, pkg)) { std::cerr << "Download failed.\n"; return 1; }
        (void)download(url + ".minisig", tmp.path / "download.xpkg.minisig");   // when there is one

        std::cout << "Installing...\n";
        return install_from(pkg);
    }

    // ── sign ──────────────────────────────────────────────────────────────────
    else if (command == "sign") {
        if (argc < 4) {
            std::cerr << "Usage: xpkg sign <pkg.xpkg> <secret.key>\n"; return 1;
        }
        fs::path pkg(argv[2]);
        std::string seckey(argv[3]);

        if (!fs::exists(pkg)) {
            std::cerr << "Error: package not found: " << pkg << "\n"; return 1;
        }
        if (!fs::exists(seckey)) {
            std::cerr << "Error: secret key not found: " << seckey << "\n"; return 1;
        }

        std::cout << "Signing " << pkg.filename().string() << "…\n";
        if (run({"minisign", "-S", "-s", seckey, "-m", pkg.string()}) != 0) {
            std::cerr << "Error: minisign failed. Is minisign installed? (pkg install minisign)\n";
            return 1;
        }
        std::cout << "Signature written: " << pkg.string() << ".minisig\n";
    }

    // ── verify ────────────────────────────────────────────────────────────────
    else if (command == "verify") {
        if (argc < 3) { std::cerr << "Usage: xpkg verify <pkg.xpkg>\n"; return 1; }
        fs::path pkg(argv[2]);

        if (!fs::exists(pkg)) {
            std::cerr << "Error: package not found: " << pkg << "\n"; return 1;
        }

        auto [ok, msg] = cli_verify(pkg);
        if (ok) {
            std::cout << "✓ " << pkg.filename().string() << ": " << msg << "\n";
            return 0;
        } else {
            std::cerr << "✗ " << pkg.filename().string() << ": " << msg << "\n";
            return 1;
        }
    }

    // ── trust ─────────────────────────────────────────────────────────────────
    else if (command == "trust") {
        if (argc < 3) {
            std::cerr << "Usage: xpkg trust <pubkey.pub|key.asc>\n"; return 1;
        }
        fs::path src(argv[2]);
        if (!fs::exists(src)) {
            std::cerr << "Error: key file not found: " << src << "\n"; return 1;
        }

        fs::path kdir = keys_dir();
        try { fs::create_directories(kdir); }
        catch (...) { std::cerr << "Error: cannot create trust directory\n"; return 1; }

        std::string ext = src.extension().string();
        bool is_ms = (ext == ".pub");
        // (Two within a second: the second was written over the first.)
        const std::string first = std::to_string(std::time(nullptr));
        std::string number = first;
        for (int n = 2; fs::exists(kdir / (number + ".pub")) || fs::exists(kdir / (number + ".asc")); ++n)
            number = first + "-" + std::to_string(n);
        std::string dest_name = number + (is_ms ? ".pub" : ".asc");
        fs::path dest = kdir / dest_name;

        try {
            fs::copy_file(src, dest, fs::copy_options::overwrite_existing);
        } catch (const std::exception& ex) {
            std::cerr << "Error: " << ex.what() << "\n"; return 1;
        }

        std::cout << "Key trusted: " << key_label(dest) << "\n";
        std::cout << "Fingerprint: " << key_fingerprint(dest) << "\n";
        std::cout << "Stored at:   " << dest << "\n";
    }

    // ── untrust ───────────────────────────────────────────────────────────────
    else if (command == "untrust") {
        if (argc < 3) {
            std::cerr << "Usage: xpkg untrust <fingerprint|filename-stem>\n"; return 1;
        }
        std::string target(argv[2]);
        fs::path kdir = keys_dir();

        if (!fs::exists(kdir)) {
            std::cerr << "Trust store is empty.\n"; return 1;
        }

        bool removed = false;
        for (const auto& e : fs::directory_iterator(kdir)) {
            if (!e.is_regular_file()) continue;
            if (e.path().stem().string() == target || key_fingerprint(e.path()) == target) {
                std::cout << "Removing key: " << key_label(e.path()) << "\n";
                fs::remove(e.path());
                removed = true;
                break;
            }
        }

        if (!removed) {
            std::cerr << "No key '" << target << "' in the trust store.\n";
            std::cout << "Trusted keys in " << kdir << ":\n";
            for (const auto& e : fs::directory_iterator(kdir)) {
                if (e.is_regular_file())
                    std::cout << "  " << key_fingerprint(e.path())
                              << "  — " << key_label(e.path()) << "\n";
            }
            return 1;
        }
        std::cout << "Done.\n";
    }

    // ── signing-policy ────────────────────────────────────────────────────────
    else if (command == "signing-policy") {
        fs::path policy_file = trust_dir() / "policy";

        if (argc < 3) {
            // Show current policy
            uint32_t req = 0, allow = 1;
            std::ifstream f(policy_file);
            std::string line;
            while (std::getline(f, line)) {
                if (line.rfind("require_signed=", 0) == 0)
                    req = (line[15] == '1') ? 1u : 0u;
                else if (line.rfind("allow_unknown=", 0) == 0)
                    allow = (line[14] == '1') ? 1u : 0u;
            }
            std::cout << "require_signed: " << (req  ? "on" : "off") << "\n";
            std::cout << "allow_unknown:  " << (allow ? "on" : "off") << "\n";
            return 0;
        }

        std::string val(argv[2]);
        if (val != "on" && val != "off") {
            std::cerr << "Usage: xpkg signing-policy [on|off]\n"; return 1;
        }

        try { fs::create_directories(trust_dir()); } catch (...) {}
        // (Beside it first: a full disk left it empty, which asks for no signature.)
        const fs::path next = policy_file.string() + ".new";
        std::ofstream f(next, std::ios::trunc);
        f << "require_signed=" << (val == "on" ? 1 : 0) << "\n";
        f << "allow_unknown="  << (val == "on" ? 0 : 1) << "\n";
        f.close();
        std::error_code ec;
        if (!f.fail()) fs::rename(next, policy_file, ec);
        if (f.fail() || ec) {
            std::error_code no;
            fs::remove(next, no);
            std::cerr << "Error: cannot write policy file\n"; return 1;
        }
        std::cout << "Package signing enforcement: " << val << "\n";
    }

    else {
        print_usage();
        return 1;
    }

    return 0;
}
