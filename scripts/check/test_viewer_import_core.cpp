// Fixture for the viewer importer's discovery and chat core (slviewerimportcore, #131, #1689):
// every platform's folder names resolve on one host (HostPlatform is a parameter), a source's
// global data folder follows its layout, accounts are listed with their labels, the account we
// are logged in as is recognised, and chat transcripts merge into ours. Synthetic trees only,
// under a temporary folder; no user data is read. Built and run by
// scripts/check/checks/viewer_import_keys.py.
#include "slviewerimportcore.h"

#include <cctype>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <sstream>

using namespace slimport;

static int g_failed = 0;
#define CHECK(cond) do { if (!(cond)) { ++g_failed; std::cerr << __LINE__ << ": CHECK failed: " #cond "\n"; } } while (0)

static fs::path g_root;

static fs::path fresh(const std::string& name)
{
    const fs::path dir = g_root / name;
    std::error_code ec;
    fs::remove_all(dir, ec);
    fs::create_directories(dir);
    return dir;
}

static void put(const fs::path& file, const std::string& text)
{
    fs::create_directories(file.parent_path());
    std::ofstream out(file, std::ios::binary | std::ios::trunc);
    out << text;
}

static std::string slurp(const fs::path& file)
{
    std::ifstream in(file, std::ios::binary);
    std::stringstream ss;
    ss << in.rdbuf();
    return ss.str();
}

static const SourceViewer* byId(const std::vector<SourceViewer>& found, const std::string& id)
{
    for (const SourceViewer& v : found)
    {
        if (v.id == id) return &v;
    }
    return nullptr;
}

static void lindenAccount(const fs::path& viewer_dir, const std::string& name)
{
    put(viewer_dir / name / "settings_per_account.xml", "<llsd><map /></llsd>\n");
}

// Firestorm on each platform: the folder names of that platform only, global data in user_settings.
static void testLindenDiscovery()
{
    const fs::path base = fresh("linden");
    lindenAccount(base / ".firestorm_x64", "jane_doe");
    lindenAccount(base / "Firestorm_x64", "jane_doe");
    lindenAccount(base / ".secondlife", "jane_doe");
    lindenAccount(base / ".secondlife", "other.aditi");   // another grid: not listed

    const std::vector<SourceViewer> linux_found = findSourceViewers({ { base, "", false } }, fs::path(), nullptr, HostPlatform::Linux);
    CHECK(linux_found.size() == 2);
    const SourceViewer* fs_linux = byId(linux_found, "firestorm");
    CHECK(fs_linux && fs_linux->dir == base / ".firestorm_x64");
    CHECK(fs_linux && fs_linux->global_dir == base / ".firestorm_x64" / "user_settings");
    CHECK(fs_linux && fs_linux->layout == SourceLayout::Linden && fs_linux->legacy_im_names);

    for (HostPlatform p : { HostPlatform::Windows, HostPlatform::Mac })
    {
        const std::vector<SourceViewer> found = findSourceViewers({ { base, "", false } }, fs::path(), nullptr, p);
        CHECK(found.size() == 1);
        CHECK(!found.empty() && found[0].dir == base / "Firestorm_x64");
        CHECK(!found.empty() && found[0].global_dir == base / "Firestorm_x64" / "user_settings");
    }

    const SourceViewer* sl = byId(linux_found, "secondlife");
    CHECK(sl != nullptr);
    if (sl)
    {
        const std::vector<SourceAccount> accounts = findAccounts(*sl);
        CHECK(accounts.size() == 1);
        CHECK(!accounts.empty() && accounts[0].name == "jane_doe" && accounts[0].label == "jane_doe" && accounts[0].agent_id.empty());
        CHECK(!accounts.empty() && accounts[0].settings_dir == base / ".secondlife" / "jane_doe");
    }

    // Our own data folder is never a source.
    const std::vector<SourceViewer> excluded = findSourceViewers({ { base, "", false } }, base / ".secondlife", nullptr, HostPlatform::Linux);
    CHECK(excluded.size() == 1 && byId(excluded, "secondlife") == nullptr);
}

// InstantMessageLogPath in the global settings is read from the source's global data folder.
static void testGlobalChatPath()
{
    const fs::path base = fresh("global_chat");
    const fs::path viewer = base / ".firestorm_x64";
    lindenAccount(viewer, "jane_doe");
    const fs::path logs = base / "logs";
    put(logs / "jane_doe" / "John Smith.txt", "[2026/10/01 10:00]  John Smith: hello\n");
    put(viewer / "user_settings" / "settings.xml",
        "<llsd><map><key>InstantMessageLogPath</key><map><key>Type</key><string>String</string><key>Value</key><string>"
            + logs.string() + "</string></map></map></llsd>\n");
    const std::vector<SourceViewer> found = findSourceViewers({ { base, "", false } }, fs::path(), nullptr, HostPlatform::Linux);
    CHECK(found.size() == 1);
    if (found.empty()) return;
    const std::vector<SourceAccount> accounts = findAccounts(found[0]);
    CHECK(accounts.size() == 1);
    CHECK(!accounts.empty() && accounts[0].chat_dir == logs / "jane_doe" && accounts[0].transcript_count == 1);
}

static void testSameAccount()
{
    SourceAccount linden;
    linden.name = "jane_doe";
    CHECK(sameAccount(linden, "jane_doe", "11111111-2222-3333-4444-555555555555"));
    CHECK(!sameAccount(linden, "john_smith", ""));
    CHECK(!sameAccount(linden, "", ""));

    SourceAccount by_id;
    by_id.name = "11111111-2222-3333-4444-555555555555";
    by_id.agent_id = by_id.name;
    CHECK(sameAccount(by_id, "jane_doe", "11111111-2222-3333-4444-555555555555"));
    CHECK(sameAccount(by_id, "", "11111111-2222-3333-4444-555555555555"));
    CHECK(sameAccount(by_id, "x", "11111111-2222-3333-4444-555555555555"));
    by_id.agent_id = "AAAAAAAA-2222-3333-4444-555555555555";
    CHECK(sameAccount(by_id, "", "aaaaaaaa-2222-3333-4444-555555555555"));
    CHECK(!sameAccount(by_id, by_id.name, "bbbbbbbb-2222-3333-4444-555555555555"));
    CHECK(!sameAccount(by_id, by_id.name, ""));
}

static const char* const UUID_A = "aaaaaaaa-1111-2222-3333-444444444444";
static const char* const UUID_B = "bbbbbbbb-1111-2222-3333-444444444444";

// A synthetic Aurora config folder: two accounts, one never logged in with a username.
static void auroraProfile(const fs::path& config)
{
    put(config / "accounts" / UUID_A / "settings_friends_groups.xml", "<llsd><map /></llsd>\n");
    put(config / "accounts" / UUID_A / "teleport_history.txt", "{'title':'Somewhere','global_pos':[256000,256000,20],'date':d\"2026-11-01T10:00:00Z\"}\n");
    put(config / "accounts" / UUID_A / "chat_logs" / "agni" / "Jane Doe.txt",
        "[2026/11/01 10:00]  Jane Doe: hello\n[2026/11/01 10:01]  You: hi\n");
    put(config / "accounts" / UUID_A / "chat_logs" / "agni" / "chat.txt", "[2026/11/01 10:02]  Someone: nearby\n");
    put(config / "accounts" / UUID_A / "chat_logs" / "agni" / "Builders (group).txt", "[2026/11/01 10:03]  Jane Doe: group line\n");
    put(config / "accounts" / UUID_A / "chat_logs" / "aditi" / "Beta Tester.txt", "[2026/11/01 10:04]  Beta Tester: beta\n");
    fs::create_directories(config / "accounts" / "BBBBBBBB-1111-2222-3333-444444444444");
    fs::create_directories(config / "accounts" / "not-an-account");
    put(config / "accounts" / "cccccccc-1111-2222-3333-444444444444.bak", "x");
    put(config / "autoreplace.xml", "<llsd><array /></llsd>\n");
    put(config / "settings.json", "{\"chat_log_location\": \"\", \"mfa_hash\": \"synthetic\"}\n");
    // Only username and agent are read; the other fields are synthetic and skipped.
    put(config / "login_accounts.json",
        std::string("[\n  {\"username\": \"J\\u00e4ne Doe\", \"uri\": \"https://login.example/cgi-bin/login.cgi\", \"remember_password\": true,\n")
            + "   \"remember_mfa\": false, \"start_location\": \"last\", \"agent\": \"" + UUID_A + "\",\n"
            + "   \"last_place\": {\"region\": \"Somewhere\", \"image\": \"00000000-0000-0000-0000-000000000000\"}},\n"
            + "  {\"username\": \"never.logged\", \"uri\": \"x\", \"remember_password\": false, \"agent\": null}\n]\n");
}

static void testAuroraDiscovery()
{
    // Linux: the XDG config home, ~/.config unless XDG_CONFIG_HOME is an absolute path.
    const fs::path home = fresh("aurora_linux");
    auroraProfile(home / ".config" / "auroraviewer");
    const SearchBase xdg = xdgBase(home, nullptr, nullptr);
    CHECK(xdg.dir == home / ".local" / "share" && xdg.xdg_config == home / ".config");
    const SearchBase relative = xdgBase(home, "data", "conf");
    CHECK(relative.dir == home / ".local" / "share" && relative.xdg_config == home / ".config");
    const SearchBase absolute = xdgBase(home, "/xdg/data", "/xdg/config");
    CHECK(absolute.dir == fs::path("/xdg/data") && absolute.xdg_config == fs::path("/xdg/config"));

    // ~/.local/share does not exist here: the config home is searched anyway.
    std::vector<std::string> log;
    const std::vector<SourceViewer> found = findSourceViewers({ { home, "", false }, xdg }, fs::path(), &log, HostPlatform::Linux);
    CHECK(found.size() == 1);
    const SourceViewer* aurora = byId(found, "aurora");
    CHECK(aurora != nullptr);
    if (aurora)
    {
        CHECK(aurora->dir == home / ".config" / "auroraviewer");
        CHECK(aurora->global_dir == aurora->dir);
        CHECK(aurora->layout == SourceLayout::Aurora && aurora->legacy_im_names && aurora->label == "Aurora");
    }
    // Aurora is not looked for in home itself, and not by the other platforms' names on Linux.
    CHECK(findSourceViewers({ { home, "", false } }, fs::path(), nullptr, HostPlatform::Linux).empty());

    // Windows: %APPDATA%\Aurora\AuroraViewer\config. macOS: Application Support/org.Aurora.AuroraViewer.
    const fs::path appdata = fresh("aurora_windows");
    auroraProfile(appdata / "Aurora" / "AuroraViewer" / "config");
    const std::vector<SourceViewer> win = findSourceViewers({ { appdata, "", false } }, fs::path(), nullptr, HostPlatform::Windows);
    CHECK(win.size() == 1 && win[0].id == "aurora" && win[0].dir == appdata / "Aurora" / "AuroraViewer" / "config");
    CHECK(findSourceViewers({ { appdata, "", false } }, fs::path(), nullptr, HostPlatform::Mac).empty());
    CHECK(findSourceViewers({ { appdata, "", false } }, fs::path(), nullptr, HostPlatform::Linux).empty());

    const fs::path support = fresh("aurora_mac");
    auroraProfile(support / "org.Aurora.AuroraViewer");
    const std::vector<SourceViewer> mac = findSourceViewers({ { support, "", false } }, fs::path(), nullptr, HostPlatform::Mac);
    CHECK(mac.size() == 1 && mac[0].id == "aurora" && mac[0].dir == support / "org.Aurora.AuroraViewer");
    CHECK(mac.size() == 1 && mac[0].global_dir == support / "org.Aurora.AuroraViewer");
    CHECK(findSourceViewers({ { support, "", false } }, fs::path(), nullptr, HostPlatform::Windows).empty());

    // AURORA_DEMO runs keep a demo/ subfolder: never a source, and its accounts are never listed.
    const fs::path demo_home = fresh("aurora_demo");
    auroraProfile(demo_home / ".config" / "auroraviewer" / "demo");
    CHECK(findSourceViewers({ xdgBase(demo_home, nullptr, nullptr) }, fs::path(), nullptr, HostPlatform::Linux).empty());
    fs::create_directories(demo_home / ".config" / "auroraviewer" / "accounts" / UUID_B);
    const std::vector<SourceViewer> with_demo = findSourceViewers({ xdgBase(demo_home, nullptr, nullptr) }, fs::path(), nullptr, HostPlatform::Linux);
    CHECK(with_demo.size() == 1);
    if (with_demo.size() == 1)
    {
        const std::vector<SourceAccount> accounts = findAccounts(with_demo[0]);
        CHECK(accounts.size() == 1 && accounts[0].agent_id == UUID_B);
        for (const SourceAccount& a : accounts)
        {
            CHECK(a.settings_dir == demo_home / ".config" / "auroraviewer" / "accounts" / UUID_B);
            CHECK(a.chat_dir == a.settings_dir / "chat_logs" / "agni");
        }
    }

    // A Flatpak's data/ + config/ are an XDG pair.
    bool flatpak_pair = false;
    const fs::path fp_home = fresh("flatpak");
    fs::create_directories(fp_home / ".var" / "app" / "org.example.Viewer");
    for (const SearchBase& b : sandboxedAppBases(fp_home))
    {
        flatpak_pair |= b.dir.filename() == "data" && b.xdg_config == b.dir.parent_path() / "config";
    }
    CHECK(flatpak_pair);
}

static void testAuroraAccounts()
{
    const fs::path home = fresh("aurora_accounts");
    const fs::path config = home / ".config" / "auroraviewer";
    auroraProfile(config);
    SourceViewer v;
    v.id = "aurora";
    v.dir = config;
    v.global_dir = config;
    v.layout = SourceLayout::Aurora;
    v.legacy_im_names = true;
    const std::vector<SourceAccount> accounts = findAccounts(v);
    CHECK(accounts.size() == 2);   // the two UUID folders; not-an-account and the .bak file are not accounts
    const SourceAccount* a = nullptr;
    const SourceAccount* b = nullptr;
    for (const SourceAccount& acc : accounts)
    {
        if (acc.agent_id == UUID_A) a = &acc;
        if (acc.agent_id == UUID_B) b = &acc;   // folder name in upper case: matched in lower case
    }
    CHECK(a && b);
    if (!a || !b) return;
    CHECK(a->name == UUID_A && a->label == "J\xC3\xA4ne Doe");
    CHECK(b->label == UUID_B);   // no username for it: the UUID is shown
    CHECK(a->settings_dir == config / "accounts" / UUID_A);
    CHECK(a->chat_dir == config / "accounts" / UUID_A / "chat_logs" / "agni");
    CHECK(a->chat_dirs.size() == 1 && a->chat_dirs[0] == a->chat_dir);
    CHECK(a->transcript_count == 3);   // the aditi transcript is not counted
    CHECK(b->transcript_count == 0);

    // Contact sets, teleport history and auto-replace resolve to the LL-format files in the profile.
    CHECK(fs::is_regular_file(a->settings_dir / "settings_friends_groups.xml"));
    CHECK(fs::is_regular_file(a->settings_dir / "teleport_history.txt"));
    CHECK(fs::is_regular_file(v.global_dir / "autoreplace.xml"));

    // The account we are logged in as, by agent id (any case).
    std::string upper = UUID_A;
    for (char& c : upper) c = (char)std::toupper((unsigned char)c);
    CHECK(sameAccount(*a, "jane_doe", upper));
    CHECK(!sameAccount(*a, a->name, UUID_B));
    CHECK(!sameAccount(*a, "jane_doe", ""));

    // login_accounts.json: only well-formed files give labels; a damaged one leaves the UUIDs.
    const auto names = readAuroraAccountNames(config / "login_accounts.json");
    CHECK(names.size() == 1 && names[0].first == UUID_A && names[0].second == "J\xC3\xA4ne Doe");
    const fs::path bad = home / "bad.json";
    for (const std::string& text : { std::string("[{\"username\": \"x\", \"agent\": \"") + UUID_A + "\"",   // cut short
                                     std::string("{\"username\": \"x\"}"),                                // not a list
                                     std::string(200, '[') + std::string(200, ']'),                       // too deep
                                     std::string("[{\"username\": \"x\\ud800\", \"agent\": \"") + UUID_A + "\"}]",   // lone surrogate
                                     std::string("") })
    {
        put(bad, text);
        CHECK(readAuroraAccountNames(bad).empty());
    }
    CHECK(readAuroraAccountNames(home / "missing.json").empty());
    put(bad, "[]");
    CHECK(readAuroraAccountNames(bad).empty());
    put(bad, std::string("[{\"agent\": \"") + UUID_B + "\", \"username\": \"Bee\\nControl\\u0007" + std::string(100, 'x') + "\"}]");
    put(config / "login_accounts.json", slurp(bad));
    for (const SourceAccount& acc : findAccounts(v))
    {
        if (acc.agent_id != UUID_B) continue;
        CHECK(acc.label.size() <= 64 && acc.label.rfind("BeeControlxx", 0) == 0);
    }
}

static void testAuroraChat()
{
    const fs::path home = fresh("aurora_chat");
    const fs::path config = home / "config";
    auroraProfile(config);
    SourceViewer v;
    v.dir = config;
    v.global_dir = config;
    v.layout = SourceLayout::Aurora;
    v.legacy_im_names = true;
    const std::vector<SourceAccount> accounts = findAccounts(v);
    const SourceAccount* a = nullptr;
    for (const SourceAccount& acc : accounts) if (acc.agent_id == UUID_A) a = &acc;
    CHECK(a != nullptr);
    if (!a) return;

    // Into an empty folder: Firestorm legacy names become ours; group and nearby keep theirs.
    const fs::path ours = home / "ours";
    fs::create_directories(ours);
    const Stats first = importChatLogs(a->chat_dirs, ours, v.legacy_im_names, false);
    CHECK(first.copied == 3 && first.failed == 0 && first.skipped == 0);
    CHECK(fs::is_regular_file(ours / "jane_doe.txt"));
    CHECK(fs::is_regular_file(ours / "chat.txt"));
    CHECK(fs::is_regular_file(ours / "Builders (group).txt"));
    CHECK(!fs::exists(ours / "beta_tester.txt"));   // aditi is not imported

    // Again: nothing new.
    const Stats again = importChatLogs(a->chat_dirs, ours, v.legacy_im_names, false);
    CHECK(again.copied == 0 && again.merged == 0 && again.same == 3);

    // Ours has an earlier line: merged in date order, ours kept, backed up once.
    const fs::path ours2 = home / "ours2";
    put(ours2 / "jane_doe.txt", "[2026/10/31 09:00]  Jane Doe: older\n");
    const Stats merged = importChatLogs(a->chat_dirs, ours2, v.legacy_im_names, false);
    CHECK(merged.merged == 1);
    const std::string text = slurp(ours2 / "jane_doe.txt");
    CHECK(text.find("older") != std::string::npos && text.find("hello") != std::string::npos && text.find("older") < text.find("hello"));
    CHECK(fs::is_regular_file(ours2 / "jane_doe.txt.pre-import"));
}

// Alchemy since 2026-10-08 on Linux: accounts in the XDG data home, global data in the config home.
static void testAlchemyXdg()
{
    const fs::path home = fresh("alchemy_xdg");
    lindenAccount(home / ".local" / "share" / "alchemynext", "jane_doe");
    put(home / ".config" / "alchemynext" / "settings.xml", "<llsd><map /></llsd>\n");
    const std::vector<SourceViewer> found = findSourceViewers({ { home, "", false }, xdgBase(home, nullptr, nullptr) }, fs::path(), nullptr,
                                                              HostPlatform::Linux);
    CHECK(found.size() == 1);
    const SourceViewer* alchemy = byId(found, "alchemy");
    CHECK(alchemy != nullptr);
    if (alchemy)
    {
        CHECK(alchemy->dir == home / ".local" / "share" / "alchemynext");
        CHECK(alchemy->global_dir == home / ".config" / "alchemynext");
        CHECK(alchemy->layout == SourceLayout::Linden && alchemy->label == "Alchemy");
        const std::vector<SourceAccount> accounts = findAccounts(*alchemy);
        CHECK(accounts.size() == 1 && accounts[0].name == "jane_doe");
    }

    // The config folder could not be made: Alchemy keeps user_settings in the data folder.
    std::error_code ec;
    fs::remove_all(home / ".config", ec);
    const std::vector<SourceViewer> fallback = findSourceViewers({ xdgBase(home, nullptr, nullptr) }, fs::path(), nullptr, HostPlatform::Linux);
    CHECK(fallback.size() == 1 && fallback[0].global_dir == home / ".local" / "share" / "alchemynext" / "user_settings");

    // XDG_DATA_HOME / XDG_CONFIG_HOME honoured; the older ~/.alchemynext is still found next to it.
    const fs::path custom = fresh("alchemy_xdg_custom");
    lindenAccount(custom / "data" / "alchemynext", "jane_doe");
    fs::create_directories(custom / "conf" / "alchemynext");
    lindenAccount(custom / "home" / ".alchemynext", "jane_doe");
    const std::string data = (custom / "data").string(), conf = (custom / "conf").string();
    const std::vector<SourceViewer> both = findSourceViewers({ { custom / "home", "", false }, xdgBase(custom / "home", data.c_str(), conf.c_str()) },
                                                             fs::path(), nullptr, HostPlatform::Linux);
    CHECK(both.size() == 2);
    bool xdg = false, legacy = false;
    for (const SourceViewer& v : both)
    {
        xdg |= v.dir == custom / "data" / "alchemynext" && v.global_dir == custom / "conf" / "alchemynext";
        legacy |= v.dir == custom / "home" / ".alchemynext" && v.global_dir == custom / "home" / ".alchemynext" / "user_settings";
    }
    CHECK(xdg && legacy);
}

int main()
{
    const char* tmp = std::getenv("VIEWER_IMPORT_TMP");
    g_root = tmp && *tmp ? fs::path(tmp) : fs::temp_directory_path() / "viewer_import_core_fixture";
    std::error_code ec;
    fs::remove_all(g_root, ec);
    fs::create_directories(g_root);

    testLindenDiscovery();
    testGlobalChatPath();
    testSameAccount();
    testAuroraDiscovery();
    testAuroraAccounts();
    testAuroraChat();
    testAlchemyXdg();

    fs::remove_all(g_root, ec);
    if (g_failed)
    {
        std::cerr << g_failed << " check(s) failed\n";
        return 1;
    }
    std::cout << "viewer import core: all checks passed\n";
    return 0;
}
