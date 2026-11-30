#include "doctest.h"
#include "gbe/build/build_log.hpp"

using namespace gbe::build;

TEST_CASE("M1.3 acceptance 7 (core part): compiler errors are found with file and line") {
    const std::string output =
        "/opt/devkitpro/devkitARM/bin/arm-none-eabi-g++ -c scripts/player.cpp -o build/scripts/player.o\n"
        "scripts/player.cpp: In function 'void update()':\n"
        "scripts/player.cpp:12:5: error: expected ';' before '}' token\n"
        "generated/gen_game.cpp:3:10: fatal error: gbe/missing.hpp: No such file or directory\n"
        "../runtime/src/core/core.cpp:7:1: warning: unused variable 'x' [-Wunused-variable]\n"
        "scripts/player.cpp:4: note: declared here\r\n"
        "main.cpp:(.text.startup.main+0x8): undefined reference to `foo()'\n"
        "make: *** [Makefile:66: build/scripts/player.o] Error 1\n";
    auto messages = parseCompilerOutput(output);
    REQUIRE(messages.size() == 5);
    CHECK(messages[0].kind == CompilerMessage::Kind::Error);
    CHECK(messages[0].file == "scripts/player.cpp");
    CHECK(messages[0].line == 12);
    CHECK(messages[0].column == 5);
    CHECK(messages[0].message == "expected ';' before '}' token");
    CHECK(messages[1].kind == CompilerMessage::Kind::Error);
    CHECK(messages[1].message == "gbe/missing.hpp: No such file or directory");
    CHECK(messages[2].kind == CompilerMessage::Kind::Warning);
    CHECK(messages[2].file == "../runtime/src/core/core.cpp");
    CHECK(messages[3].kind == CompilerMessage::Kind::Note);
    CHECK(messages[3].column == 0);
    CHECK(messages[4].file == "main.cpp");
    CHECK(messages[4].line == 0);
    CHECK(messages[4].message == "undefined reference to `foo()'");
}