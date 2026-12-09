#pragma once
/**
 * Test servers, Java apps started from their packages for the tests, and stopped when the tests exit.
 *
 *     jserv-sample     semantic-jserv/jserv-sample$ invoke package --target <anclient.cmake>/tests/jsample
 *     regist-central   Semantic-Network/registration/jserv$ invoke package --target <anclient.cmake>/tests/regist-central
 *
 *     <package>/
 *         bin/<jar>                  e.g. jserv-sample-1.5.9.jar, synodict.central-0.1.9.jar
 *         WEB-INF/settings.json      "port"
 *         volume/, regist-vol/, ...  test dbs
 *
 * A server is started once, by the first test suite using it, with "java -jar bin/<jar>" in the package folder,
 * output to <package>/server.log, and stopped at googletest's global tear-down.
 * If a server is already answering at the port, e.g. started in an IDE, it is used and not stopped.
 *
 * If a server is not available, the suites using it are skipped, and the invoke line is printed after all
 * the tests, below googletest's summary.
 */

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <format>
#include <fstream>
#include <iostream>
#include <string>
#include <thread>
#include <vector>

#include <gtest/gtest.h>
#include <cpr/cpr.h>
#include <nlohmann/json.hpp>

#ifdef _WIN32
#include <windows.h>
#else
#include <fcntl.h>
#include <signal.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

#ifndef ANCLIENT_TESTS_DIR
#define ANCLIENT_TESTS_DIR "."
#endif

namespace anclient_test {

namespace fs = std::filesystem;

class TestServ {
public:
    std::string name;
    fs::path pkg;
    std::string jar_prefix;     // e.g. "jserv-sample-"
    std::string servpath;       // e.g. "jserv-sample"
    std::string invoke;         // how to create the package
    std::string ctrl_stop;      // body posted to ctrl.less to stop; empty: end the process

    std::string jserv;          // http://127.0.0.1:<port>/<servpath>
    std::string why;            // why not available, empty if it is

    /** jserv-sample at 8080, stopped by JsampleCtrl. */
    static TestServ& jsample() {
        static TestServ s{"jserv-sample", "jsample", "jserv-sample-", "jserv-sample", 8080,
            "semantic-jserv/jserv-sample$ invoke package --target ",
            R"({"type": "io.odysz.semantic.jprotocol.AnsonMsg", "port": "ctrl", "code": "ok", "version": "1.1", "seq": 0, )"
            R"("body": [{"type": "io.odysz.semantic.jprotocol.UserReq", "a": "stop", "uri": "anclient.cmake/test"}]})"};
        return s;
    }

    /** regist-central at 8999, the same as settings/test-regist-central.json. */
    static TestServ& regist_central() {
        static TestServ s{"regist-central", "regist-central", "synodict.central-", "regist-central", 8999,
            "Semantic-Network/registration/jserv$ invoke package --target ", ""};
        return s;
    }

    /** @param port the default, if the package's WEB-INF/settings.json is not found */
    TestServ(std::string name, const std::string& folder, std::string jar_prefix, std::string servpath, int port,
             const std::string& invoke, std::string ctrl_stop)
        : name(std::move(name)), pkg(fs::absolute(fs::path(ANCLIENT_TESTS_DIR) / folder)),
          jar_prefix(std::move(jar_prefix)), servpath(std::move(servpath)),
          invoke(invoke + pkg.string()), ctrl_stop(std::move(ctrl_stop)) {
        jserv = std::format("http://127.0.0.1:{}/{}", settings_port(port), this->servpath);
    }

    bool running() const { return tried && why.empty(); }

    /**
     * Uses the running server, or starts the package's, once.
     * If not available, prints the invoke line at exit.
     * @return running()
     */
    bool start(int timeout = 90) {
        if (tried) return running();
        tried = true;

        if (ping()) return true;

        fs::path jar = find_jar();
        if (jar.empty())
            why = "No package. " + invoke;
        else if (!spawn(jar.filename()))
            why = "Failed to start java -jar " + jar.string() + ". Set JAVA_HOME or PATH.";
        else {
            for (auto t0 = std::chrono::steady_clock::now();
                 std::chrono::steady_clock::now() - t0 < std::chrono::seconds(timeout);
                 std::this_thread::sleep_for(std::chrono::milliseconds(500))) {
                if (ping()) return true;
                if (exited()) break;
            }
            kill();
            why = std::format("Not answering at {}, see {}", jserv, (pkg / "server.log").string());
        }

        unavailable().push_back(std::format("!!  Tests skipped, {} is not available:\n!!\n!!      {}\n!!\n", name, why));
        if (unavailable().size() == 1)
            std::atexit(print_unavailable);
        return false;
    }

    /** Stops the server if started by start(). */
    void stop(int timeout = 30) {
        if (!started()) return;

        if (!ctrl_stop.empty())
            cpr::Post(cpr::Url{jserv + "/ctrl.less"}, cpr::Header{{"Content-Type", "application/json"}},
                      cpr::Body{ctrl_stop}, cpr::Timeout{5000});
        else
            terminate();

        for (auto t0 = std::chrono::steady_clock::now();
             std::chrono::steady_clock::now() - t0 < std::chrono::seconds(timeout);
             std::this_thread::sleep_for(std::chrono::milliseconds(200)))
            if (exited()) return;
        kill();
    }

private:
    bool tried = false;

    /** Messages, not the servers, which can be destroyed before print_unavailable() at exit. */
    static std::vector<std::string>& unavailable() {
        static std::vector<std::string> v;
        return v;
    }

    /** After main(), i.e. below googletest's summary. */
    static void print_unavailable() {
        std::string bar(100, '!');
        std::cout << "\n" << bar << "\n";
        for (const std::string& m : unavailable())
            std::cout << m;
        std::cout << bar << "\n" << std::flush;
    }

    int settings_port(int deflt) const {
        std::ifstream f(pkg / "WEB-INF" / "settings.json");
        if (!f.is_open()) return deflt;
        auto j = nlohmann::json::parse(f, nullptr, false);
        return !j.is_discarded() && j.contains("port") ? j["port"].get<int>() : deflt;
    }

    bool ping() const {
        cpr::Response r = cpr::Get(cpr::Url{jserv + "/echo.less"}, cpr::Timeout{2000});
        return r.error.code == cpr::ErrorCode::OK && r.status_code > 0;
    }

    fs::path find_jar() const {
        std::vector<fs::path> jars;
        std::error_code ec;
        for (auto& e : fs::directory_iterator(pkg / "bin", ec)) {
            std::string n = e.path().filename().string();
            if (n.starts_with(jar_prefix) && n.ends_with(".jar"))
                jars.push_back(e.path());
        }
        std::sort(jars.begin(), jars.end());
        return jars.empty() ? fs::path{} : jars.back();
    }

    static std::string java_exe() {
        const char* home = std::getenv("JAVA_HOME");
#ifdef _WIN32
        fs::path exe = home && *home ? fs::path(home) / "bin" / "java.exe" : fs::path{};
#else
        fs::path exe = home && *home ? fs::path(home) / "bin" / "java" : fs::path{};
#endif
        return !exe.empty() && fs::is_regular_file(exe) ? exe.string() : "java";
    }

#ifdef _WIN32
    PROCESS_INFORMATION proc{};

    bool started() const { return proc.hProcess != nullptr; }

    bool spawn(const fs::path& jar) {
        SECURITY_ATTRIBUTES sa{sizeof(sa), nullptr, TRUE};
        HANDLE log = CreateFileA((pkg / "server.log").string().c_str(), GENERIC_WRITE, FILE_SHARE_READ,
                                 &sa, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        STARTUPINFOA si{};
        si.cb = sizeof(si);
        si.dwFlags = STARTF_USESTDHANDLES;
        si.hStdOutput = log;
        si.hStdError = log;

        std::string cmd = std::format(R"("{}" -Dfile.encoding=UTF-8 -jar "bin\{}")", java_exe(), jar.string());
        BOOL ok = CreateProcessA(nullptr, cmd.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW,
                                 nullptr, pkg.string().c_str(), &si, &proc);
        if (log != INVALID_HANDLE_VALUE) CloseHandle(log);
        return ok;
    }

    bool exited() {
        if (!started()) return true;
        if (WaitForSingleObject(proc.hProcess, 0) != WAIT_OBJECT_0) return false;
        CloseHandle(proc.hProcess);
        CloseHandle(proc.hThread);
        proc = {};
        return true;
    }

    void terminate() { if (started()) TerminateProcess(proc.hProcess, 0); }

    void kill() {
        if (!started()) return;
        TerminateProcess(proc.hProcess, 1);
        WaitForSingleObject(proc.hProcess, 5000);
        exited();
    }
#else
    pid_t pid = -1;

    bool started() const { return pid > 0; }

    bool spawn(const fs::path& jar) {
        std::string java = java_exe(), j = "bin/" + jar.string(), log = (pkg / "server.log").string(), dir = pkg.string();
        pid = fork();
        if (pid < 0) return false;
        if (pid == 0) {
            if (chdir(dir.c_str()) != 0) _exit(127);
            int fd = open(log.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0644);
            if (fd >= 0) { dup2(fd, STDOUT_FILENO); dup2(fd, STDERR_FILENO); close(fd); }
            int in = open("/dev/null", O_RDONLY);
            if (in >= 0) { dup2(in, STDIN_FILENO); close(in); }
            execlp(java.c_str(), java.c_str(), "-Dfile.encoding=UTF-8", "-jar", j.c_str(), (char*)nullptr);
            _exit(127);
        }
        return true;
    }

    bool exited() {
        if (!started()) return true;
        if (waitpid(pid, nullptr, WNOHANG) == 0) return false;
        pid = -1;
        return true;
    }

    void terminate() { if (started()) ::kill(pid, SIGTERM); }

    void kill() {
        if (!started()) return;
        ::kill(pid, SIGKILL);
        waitpid(pid, nullptr, 0);
        pid = -1;
    }
#endif
};


/** Stops the test servers started by the tests, at googletest's global tear-down. */
class TestServsStopper : public ::testing::Environment {
public:
    void TearDown() override {
        TestServ::jsample().stop();
        TestServ::regist_central().stop();
    }
};

inline ::testing::Environment* const test_servs_stopper = ::testing::AddGlobalTestEnvironment(new TestServsStopper);


/** Base of the test suites requiring jserv-sample, e.g. class ANCLIENT : public JSampleSuite {}; */
class JSampleSuite : public ::testing::Test {
protected:
    static void SetUpTestSuite() {
        if (!TestServ::jsample().start())
            GTEST_SKIP() << "jserv-sample is not available, see the end of the output.";
    }
};

/** Base of the test suites requiring regist-central. */
class RegistCentralSuite : public ::testing::Test {
protected:
    static void SetUpTestSuite() {
        if (!TestServ::regist_central().start())
            GTEST_SKIP() << "regist-central is not available, see the end of the output.";
    }
};

}
