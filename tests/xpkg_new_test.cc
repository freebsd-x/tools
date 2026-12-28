#include "../xpkg_new.h"

#include <gtest/gtest.h>

#include <cstdlib>
#include <unistd.h>

using namespace xpkg_new;

TEST(XpkgNew, Names) {
    EXPECT_EQ(whyNot("Timer"), "");
    EXPECT_EQ(whyNot("Timer2"), "");
    EXPECT_NE(whyNot(""), "");
    EXPECT_NE(whyNot("2Timer"), "");
    EXPECT_NE(whyNot("My App"), "");
    EXPECT_NE(whyNot("../x"), "");
    EXPECT_NE(whyNot(std::string(33, 'a')), "");
}

TEST(XpkgNew, WordsOnly) {
    EXPECT_EQ(wordReplaced("hello hello_world Othello (hello)", "hello", "timer"), "timer hello_world Othello (timer)");
    EXPECT_EQ(wordReplaced("project('hello', 'cpp'", "hello", "timer"), "project('timer', 'cpp'");
    EXPECT_EQ(wordReplaced("", "hello", "timer"), "");
}

TEST(XpkgNew, BuildFilesSayTheNewNameSourceKeepsItsWords) {
    EXPECT_EQ(renamed("cp build/hello Hello.xapp/bin/hello", "bundle.sh", "Hello", "Timer"), "cp build/timer Timer.xapp/bin/timer");
    EXPECT_EQ(renamed("\"identifier\": \"org.example.hello\"", "manifest.json", "Hello", "Timer"), "\"identifier\": \"org.example.timer\"");
    const std::string source = "// Hello: a small app\nauto t = text(\"Hello! Who's there?\");\nXApplication::setTitle(\"Hello\");\n";
    EXPECT_EQ(renamed(source, "src/main.cc", "Hello", "Timer"),
              "// Timer: a small app\nauto t = text(\"Hello! Who's there?\");\nXApplication::setTitle(\"Timer\");\n");
}

struct Scratch {
    fs::path dir;
    Scratch() {
        char name[] = "/tmp/xpkg-new-XXXXXX";
        dir = ::mkdtemp(name);
    }
    ~Scratch() { std::error_code ec; fs::remove_all(dir, ec); }
    void put(const fs::path& file, const std::string& text) const {
        fs::create_directories((dir / file).parent_path());
        std::ofstream(dir / file) << text;
    }
    [[nodiscard]] std::string get(const fs::path& file) const {
        std::ifstream in(dir / file);
        std::stringstream s;
        s << in.rdbuf();
        return s.str();
    }
};

TEST(XpkgNew, AStarterBecomesTheNewApp) {
    Scratch s;
    s.put("starter/meson.build", "project('hello', 'cpp')\nexecutable('hello', 'src/main.cc')\n");
    s.put("starter/bundle.sh", "#!/bin/sh\nxpkg install Hello.xapp\n");
    fs::permissions(s.dir / "starter/bundle.sh", fs::perms::owner_all);
    s.put("starter/src/main.cc", "// Hello: x\nXApplication::setTitle(\"Hello\");\n");
    s.put("starter/Hello.xapp/manifest.json", "{\"name\": \"Hello\", \"executable\": \"bin/hello\"}");
    s.put("starter/Hello.xapp/Resources/icon.svg", "<svg>hello</svg>");
    s.put("starter/Hello.xapp/bin/hello", "built");
    s.put("starter/build/build.ninja", "left by a build");

    EXPECT_EQ(make(s.dir / "starter", s.dir / "timer", "Timer"), "");
    EXPECT_EQ(s.get("timer/meson.build"), "project('timer', 'cpp')\nexecutable('timer', 'src/main.cc')\n");
    EXPECT_EQ(s.get("timer/Timer.xapp/manifest.json"), "{\"name\": \"Timer\", \"executable\": \"bin/timer\"}");
    EXPECT_EQ(s.get("timer/src/main.cc"), "// Timer: x\nXApplication::setTitle(\"Timer\");\n");
    EXPECT_EQ(s.get("timer/Timer.xapp/Resources/icon.svg"), "<svg>hello</svg>");   // a picture is copied as it is
    EXPECT_EQ(::access((s.dir / "timer/bundle.sh").c_str(), X_OK), 0);
    EXPECT_FALSE(fs::exists(s.dir / "timer/build"));
    EXPECT_FALSE(fs::exists(s.dir / "timer/Timer.xapp/bin"));
    EXPECT_FALSE(fs::exists(s.dir / "timer/Hello.xapp"));

    EXPECT_NE(make(s.dir / "starter", s.dir / "timer", "Timer"), "");       // there already
    EXPECT_NE(make(s.dir / "starter", s.dir / "x", "9lives"), "");
    EXPECT_FALSE(fs::exists(s.dir / "x"));
    EXPECT_NE(make(s.dir / "nowhere", s.dir / "y", "Why"), "");
}

// The real starters, when the test runs in the source tree.
TEST(XpkgNew, TheRealStarters) {
    Scratch s;
    for (const char* which : {"sdk/xkit/template", "sdk/xkit/template-canvas", "sdk/xgame/template", "sdk/x3d/template"}) {
        const fs::path from = fs::path(XPKG_SOURCE_ROOT) / which;
        if (!fs::exists(from)) GTEST_SKIP() << "no " << from;
        const fs::path to = s.dir / fs::path(which).parent_path().filename() / fs::path(which).filename();
        ASSERT_EQ(make(from, to, "Timer"), "");
        EXPECT_NE(s.get(to / "Timer.xapp/manifest.json").find("org.example.timer"), std::string::npos);
        EXPECT_NE(s.get(to / "meson.build").find("executable('timer'"), std::string::npos);
        EXPECT_NE(s.get(to / "bundle.sh").find("Timer.xapp/bin/timer"), std::string::npos);
        const std::string main = s.get(to / "src/main.cc");
        EXPECT_TRUE(main.find("setTitle(\"Timer\")") != std::string::npos || main.find(".title = \"Timer\"") != std::string::npos) << which;
        for (const auto& e : fs::recursive_directory_iterator(to))
            if (e.is_regular_file() && e.path().extension() != ".svg") {
                const std::string text = s.get(fs::relative(e.path(), s.dir));
                if (e.path().extension() == ".cc" || e.path().extension() == ".h") continue;
                for (const char* old : {"hello", "board", "starfall", "gizmo"}) EXPECT_EQ(wordReplaced(text, old, ""), text) << e.path();
            }
    }
}
