#if !defined(_WIN32)
#define _XOPEN_SOURCE 700
#endif

#include <stdlib.h>

#include "asking.h"
#include "checkout.h"
#include "environment/session.h"
#include "held_file.h"
#include "links.h"
#include "real_folder.h"
#include "server_address.h"
#include "servers.h"
#include "spisor/allocation.h"

#if defined(_WIN32)
#include <direct.h>
#define REMOVE_FOLDER _rmdir
#else
#include <unistd.h>
#define REMOVE_FOLDER rmdir
#endif

/**
 * @file
 * The servers a page shows, from the files Claude Code 2.1.358 wrote and what it said of them. Every key in them has the
 * word secret in it, so an answer without that word tells none.
 */

#define UNREADABLE "an address that cannot be read"
#define VARIABLE "an address with a variable in it"
#define SERVER_SHOWN(id, name, scope, kind, address, state, can_sign_in)                                                             \
    "{\"id\":\"" id "\",\"name\":\"" name "\",\"scope\":\"" scope "\",\"kind\":\"" kind "\",\"address\":\"" address                      \
    "\",\"state\":\"" state "\",\"canSignIn\":" can_sign_in ",\"signInRefusal\":null}"
#define SERVER(name, scope, kind, address, state, can_sign_in)                                                         \
    SERVER_SHOWN(name, name, scope, kind, address, state, can_sign_in)
#define RECORDED                                                                                                       \
    "[" SERVER("loc", "local", "stdio", "npx", "on", "false") ","                                          \
        SERVER("proj", "project", "stdio", "program", "waits-for-approval", "false") ","                                \
        SERVER("remote", "user", "http", UNREADABLE, "on", "true") ","                                      \
        SERVER("old", "user", "sse", "127.0.0.1:9", "on", "true") ","                                          \
        SERVER("off", "user", "stdio", "true", "disabled", "false") "]"
#define CHECKED                                                                                                        \
    "[{\"id\":\"plugin:pear:seeds\",\"name\":\"plugin:pear:seeds\",\"state\":\"failed\",\"why\":\"it ended before it answered\"},"                  \
    "{\"id\":\"remote\",\"name\":\"remote\",\"state\":\"failed\",\"why\":\"nothing answers at its address\"},"                           \
    "{\"id\":\"old\",\"name\":\"old\",\"state\":\"failed\",\"why\":\"nothing answers at its address\"},"                              \
    "{\"id\":\"off\",\"name\":\"off\",\"state\":\"disabled\",\"why\":null},"                                                          \
    "{\"id\":\"proj\",\"name\":\"proj\",\"state\":\"waits-for-approval\",\"why\":null},"                                               \
    "{\"id\":\"loc\",\"name\":\"loc\",\"state\":\"failed\",\"why\":\"it did not answer in time\"}]"
#define CHECKED_ON_WINDOWS                                                                                             \
    "[{\"id\":\"good\",\"name\":\"good\",\"state\":\"connected\",\"why\":null},"                                                        \
    "{\"id\":\"gone\",\"name\":\"gone\",\"state\":\"failed\",\"why\":\"it ended before it answered\"},"                               \
    "{\"id\":\"ends\",\"name\":\"ends\",\"state\":\"failed\",\"why\":\"it ended before it answered\"},"                               \
    "{\"id\":\"signin\",\"name\":\"signin\",\"state\":\"needs-sign-in\",\"why\":null},"                                                   \
    "{\"id\":\"closed\",\"name\":\"closed\",\"state\":\"failed\",\"why\":\"nothing answers at its address\"},"                          \
    "{\"id\":\"off\",\"name\":\"off\",\"state\":\"disabled\",\"why\":null},"                                                          \
    "{\"id\":\"proj\",\"name\":\"proj\",\"state\":\"waits-for-approval\",\"why\":null}]"
#define DIAGNOSED                                                                                                      \
    "[{\"id\":\"off\",\"name\":\"off\",\"state\":\"disabled\",\"why\":null},"                                                         \
    "{\"id\":\"twice\",\"name\":\"twice\",\"state\":\"waits-for-approval\",\"why\":null},"                                              \
    "{\"id\":\"loc\",\"name\":\"loc\",\"state\":\"failed\",\"why\":\"it did not answer in time\"},"                                   \
    "{\"id\":\"inwt\",\"name\":\"inwt\",\"state\":\"failed\",\"why\":\"it ended before it answered\"}]"

static void expect_no_key(const cJSON *value, const char *label) {
    char *text = cJSON_PrintUnformatted(value);
    if (text == NULL || strstr(text, "secret") != NULL || strstr(text, "pw") != NULL || strstr(text, "KEY") != NULL) {
        fprintf(stderr, "%s: a key is in %s\n", label, text == NULL ? "(nothing)" : text);
        check_failures++;
    }
    cJSON_free(text);
}

static char *folder_in(const char *folder, const char *name) {
    char *path = below(folder, name);
    CHECK(spisor_make_directories(path) == SPISOR_OK);
    return path;
}

/** Writes the recorded state for the project folder, as if Claude Code had been started there. */
static void write_state(const asking_page *page, const char *folder) {
    char *recorded = read_text(RECORDED_FOLDER, "state.json");
    cJSON *state = cJSON_Parse(recorded);
    cJSON *projects = cJSON_GetObjectItemCaseSensitive(state, "projects");
    cJSON *project = cJSON_DetachItemFromArray(projects, 0);
    CHECK(project != NULL && cJSON_AddItemToObject(projects, folder, project));
    char *text = cJSON_Print(state);
    CHECK(strstr(text, "secret-header") != NULL && strstr(text, "secret-local") != NULL);
    write_text(page->folder, ".claude.json", text);
    cJSON_free(text);
    cJSON_Delete(state);
    spisor_memory_release(recorded);
}

/** The page of a user whose settings and state are in its folder. */
static void open_configured(asking_page *page, const char *label) {
    open_page(page, label);
    cJSON_AddStringToObject(page->environment, "CLAUDE_CONFIG_DIR", page->folder);
}

/** What a page of a computer whose organization manages what lies in the folder `managed` of the page is started with. */
static claude_session session_of(const asking_page *page, const char *managed, const char *const *arguments, size_t count) {
    return (claude_session){.environment = page->environment,
                            .folder = page->place.directory,
                            .arguments = arguments,
                            .argument_count = count,
                            .managed = {.folder = managed}};
}

/** Expects the servers in the folder at place to be expected, and none unreadable but the file unreadable names. */
static void expect_servers(const asking_page *page, const char *expected, const char *unreadable, const char *label) {
    cJSON *refusal = NULL;
    const claude_session session = session_of(page, NULL, NULL, 0);
    cJSON *servers = claude_servers(&session, page->place.binary, NULL, &refusal);
    CHECK(refusal == NULL);
    CHECK(cJSON_IsNull(member(servers, "refusal")));
    expect_json(member(servers, "servers"), expected, label);
    CHECK(cJSON_GetArraySize(member(servers, "unreadable")) == (unreadable != NULL));
    if (unreadable != NULL) {
        const char *named = cJSON_GetStringValue(cJSON_GetArrayItem(member(servers, "unreadable"), 0));
        CHECK(named != NULL && strstr(named, unreadable) != NULL);
    }
    expect_no_key(servers, label);
    cJSON_Delete(servers);
}

/** Expects the first server a page started with session shows to be in state. */
static void expect_session_state(const claude_session *session, const char *state, const char *label) {
    cJSON *refusal = NULL;
    cJSON *servers = claude_servers(session, FAKE_CLAUDE_PATH, NULL, &refusal);
    CHECK(refusal == NULL);
    check_text(json_text(cJSON_GetArrayItem(member(servers, "servers"), 0), "state"), state, label);
    cJSON_Delete(servers);
}

static void expect_state(const asking_page *page, const char *state, const char *label) {
    const claude_session session = session_of(page, NULL, NULL, 0);
    expect_session_state(&session, state, label);
}

static void the_list_has_every_server_and_no_key(void) {
    asking_page page;
    open_configured(&page, "servers");
    char *project = folder_in(page.folder, "orchard");
    char *git = folder_in(project, ".git");
    char *deep = folder_in(project, "deep");
    page.place.directory = deep;
    expect_servers(&page, "[]", NULL, "no file");
    write_state(&page, project);
    char *servers = read_text(RECORDED_FOLDER, "project-servers.json");
    write_text(project, ".mcp.json", servers);
    expect_servers(&page, RECORDED, NULL, "as recorded");
    CHECK(!has_file(page.folder, "calls"));
    spisor_memory_release(servers);
    spisor_memory_release(deep);
    spisor_memory_release(git);
    spisor_memory_release(project);
    close_page(&page);
}

static void the_nearest_server_of_a_name_is_the_one(void) {
    asking_page page;
    open_configured(&page, "nearest");
    char *deep = folder_in(page.folder, "deep");
    page.place.directory = deep;
    write_text(page.folder, ".mcp.json", "{\"mcpServers\":{\"twice\":{\"command\":\"above\"},\"a\":{\"command\":\"b\"}}}");
    write_text(deep, ".mcp.json", "{\"mcpServers\":{\"twice\":{\"command\":\"here\"}}}");
    write_text(page.folder, ".claude.json", "{\"mcpServers\":{\"a\":{\"command\":\"c\"}}}");
    expect_servers(&page,
                   "[" SERVER("twice", "project", "stdio", "here", "waits-for-approval", "false") ","
                   SERVER("a", "project", "stdio", "b", "waits-for-approval", "false") "]",
                   NULL, "one name in three files");
    write_text(page.folder, "settings.json", "{\"disabledMcpjsonServers\":[\"a\"],\"enabledMcpjsonServers\":[\"twice\"]}");
    expect_servers(&page,
                   "[" SERVER("twice", "project", "stdio", "here", "on", "false") ","
                   SERVER("a", "project", "stdio", "b", "rejected", "false") "]",
                   NULL, "answered by the user");
    write_text(page.folder, "settings.json", "{\"enableAllProjectMcpServers\":true}");
    write_text(page.folder, ".mcp.json", "{\"mcpServers\":");
    expect_servers(&page,
                   "[" SERVER("twice", "project", "stdio", "here", "on", "false") ","
                   SERVER("a", "user", "stdio", "c", "on", "false") "]",
                   ".mcp.json", "a file that is damaged");
    spisor_memory_release(deep);
    close_page(&page);
}

#define APPROVED "\"enabledMcpjsonServers\":[\"twice\"]"
#define REJECTED "\"disabledMcpjsonServers\":[\"twice\"]"
#define DISABLED "\"disabledMcpServers\":[\"twice\"]"
#define WAITS "waits-for-approval"
#define TRUSTED "\"hasTrustDialogAccepted\":true"

static void add_project(cJSON *projects, const char *folder, const char *members) {
    const char *parts[3] = {"{", members, "}"};
    char *project = spisor_joined_text(parts, 3);
    CHECK(cJSON_AddItemToObject(projects, folder, cJSON_Parse(project)));
    spisor_memory_release(project);
}

/** Writes the state of a user whose project at folder holds members, and the one at other, NULL for none, other_members. */
static void write_projects(const asking_page *page, const char *folder, const char *members, const char *other,
                           const char *other_members) {
    cJSON *state = cJSON_CreateObject();
    cJSON *projects = cJSON_AddObjectToObject(state, "projects");
    add_project(projects, folder, members);
    if (other != NULL) {
        add_project(projects, other, other_members);
    }
    char *text = cJSON_Print(state);
    write_text(page->folder, ".claude.json", text);
    cJSON_free(text);
    cJSON_Delete(state);
}

static void write_project(const asking_page *page, const char *folder, const char *members) {
    write_projects(page, folder, members, NULL, NULL);
}

#define ONE_OF_THE_PROJECT(state) "[" SERVER("twice", "project", "stdio", "here", state, "false") "]"

/** @implNote Seen in Claude Code 2.1.358: it reads the approvals at the root of the repository but on Windows. */
static void an_approval_counts_where_claude_code_reads_it(void) {
    asking_page page;
    open_configured(&page, "approved");
    char *project = folder_in(page.folder, "orchard");
    char *git = folder_in(project, ".git");
    char *deep = folder_in(project, "deep");
    char *rooted = folder_in(project, ".claude");
    char *own = folder_in(deep, ".claude");
    page.place.directory = deep;
    write_text(project, ".mcp.json", "{\"mcpServers\":{\"twice\":{\"command\":\"here\"}}}");
    write_project(&page, project, TRUSTED);
    write_text(rooted, "settings.local.json", "{\"enabledMcpjsonServers\":[\"twice\"]}");
    expect_servers(&page, IS_WINDOWS ? ONE_OF_THE_PROJECT("waits-for-approval") : ONE_OF_THE_PROJECT("on"), NULL,
                   "approved at the root");
    write_text(own, "settings.local.json", "\xEF\xBB\xBF{\"enabledMcpjsonServers\":[\"twice\"]}");
    expect_servers(&page, ONE_OF_THE_PROJECT("on"), NULL, "approved in the folder, in a file with a mark");
    page.place.directory = project;
    spisor_memory_release(own);
    spisor_memory_release(rooted);
    spisor_memory_release(deep);
    spisor_memory_release(git);
    spisor_memory_release(project);
    close_page(&page);
}

/** Has the folder git keeps for a worktree name the `.git` of the worktree at root, as git does. */
static void write_way_back(const char *git, const char *root) {
    char *link = below(root, ".git");
    write_text(git, "gitdir", link);
    spisor_memory_release(link);
}

/** A project with one server of its own, below the folder of the page, freed. */
static char *open_project(asking_page *page, const char *label) {
    open_configured(page, label);
    char *project = folder_in(page->folder, "orchard");
    spisor_memory_release(folder_in(project, ".git"));
    spisor_memory_release(folder_in(project, ".claude"));
    spisor_memory_release(folder_in(project, "deep/er"));
    write_text(project, ".mcp.json", "{\"mcpServers\":{\"twice\":{\"command\":\"here\"}}}");
    page->place.directory = project;
    return project;
}

/** @implNote Each seen in what `claude mcp list` of 2.1.358 answers, which leaves a rejected server out. */
static void a_projects_own_approval_counts_once_it_is_trusted(void) {
    asking_page page;
    char *project = open_project(&page, "trust");
    static const char *const OWN[] = {".claude/settings.json", ".claude/settings.local.json"};
    for (size_t index = 0; index < 2; index++) {
        write_text(project, OWN[index], "{" APPROVED "}");
        write_project(&page, project, "\"allowedTools\":[]");
        expect_servers(&page, ONE_OF_THE_PROJECT("waits-for-approval"), NULL, "approved by a project nobody trusts");
        write_project(&page, project, TRUSTED);
        expect_servers(&page, ONE_OF_THE_PROJECT("on"), NULL, "approved by a trusted project");
        write_text(project, OWN[index], "{\"enableAllProjectMcpServers\":true}");
        expect_servers(&page, ONE_OF_THE_PROJECT("on"), NULL, "all approved by a trusted project");
        write_project(&page, project, "\"allowedTools\":[]");
        expect_servers(&page, ONE_OF_THE_PROJECT("waits-for-approval"), NULL, "all approved by one nobody trusts");
        write_text(project, OWN[index], "{" REJECTED "}");
        expect_servers(&page, ONE_OF_THE_PROJECT("rejected"), NULL, "rejected by a project nobody trusts");
        remove_text(project, OWN[index]);
    }
    write_project(&page, project, APPROVED);
    expect_servers(&page, ONE_OF_THE_PROJECT("waits-for-approval"), NULL, "approved in the state, not trusted");
    write_project(&page, project, APPROVED "," TRUSTED);
    expect_servers(&page, ONE_OF_THE_PROJECT("on"), NULL, "approved in the state, trusted");
    write_project(&page, project, REJECTED);
    write_text(page.folder, "settings.json", "{" APPROVED "}");
    expect_servers(&page, ONE_OF_THE_PROJECT("rejected"), NULL, "rejected in the state, approved by the user");
    remove_text(page.folder, ".claude.json");
    expect_servers(&page, ONE_OF_THE_PROJECT("on"), NULL, "approved by the user for every project");
    remove_text(page.folder, "settings.json");
    spisor_memory_release(project);
    close_page(&page);
}

static void servers_and_trust_are_those_of_the_older_state_file(void) {
    asking_page page;
    char *project = open_project(&page, "older");
    write_text(project, ".claude/settings.json", "{" APPROVED "}");
    write_project(&page, project, TRUSTED);
    write_text(page.folder, ".config.json", "{\"mcpServers\":{\"a\":{\"command\":\"c\"}}}");
    expect_servers(&page, "[" SERVER("twice", "project", "stdio", "here", "waits-for-approval", "false") "," SERVER("a", "user", "stdio", "c", "on", "false") "]",
                   NULL, "servers of the older, trust of the other alone");
    char *trusting = read_text(page.folder, ".claude.json");
    write_text(page.folder, ".config.json", trusting);
    write_text(page.folder, ".claude.json", "{\"mcpServers\":{\"a\":{\"command\":\"c\"}}}");
    expect_servers(&page, ONE_OF_THE_PROJECT("on"), NULL, "trust of the older, servers of the other alone");
    spisor_memory_release(trusting);
    spisor_memory_release(project);
    close_page(&page);
}

/** Expects the servers to be told with the file called name as unreadable, and why nothing is known of the project's. */
static void expect_unreadable_state(const asking_page *page, const char *name) {
    cJSON *refusal = NULL;
    const claude_session session = session_of(page, NULL, NULL, 0);
    cJSON *servers = claude_servers(&session, page->place.binary, NULL, &refusal);
    const char *named = cJSON_GetStringValue(cJSON_GetArrayItem(member(servers, "unreadable"), 0));
    const char *message = json_text(member(servers, "refusal"), "message");
    CHECK(refusal == NULL);
    expect_json(member(servers, "servers"), ONE_OF_THE_PROJECT("not-known"), name);
    CHECK(named != NULL && strstr(named, name) != NULL);
    CHECK(message != NULL && strstr(message, name) != NULL && strstr(message, " cannot be read") != NULL);
    cJSON_Delete(servers);
}

static void a_state_file_nobody_can_read_is_told_and_not_taken_for_none(void) {
    static const char *const FILES[] = {".claude.json", ".config.json"};
    asking_page page;
    char *project = open_project(&page, "held");
    for (size_t index = 0; index < sizeof FILES / sizeof *FILES; index++) {
        held_file held;
        char *path = below(page.folder, FILES[index]);
        write_text(page.folder, FILES[index], "{\"mcpServers\":{\"a\":{\"command\":\"c\"}}}");
        if (hold_file(&held, path)) {
            expect_unreadable_state(&page, FILES[index]);
        }
        let_go_soon(&held);
        expect_servers(&page, "[" SERVER("twice", "project", "stdio", "here", "waits-for-approval", "false") "," SERVER("a", "user", "stdio", "c", "on", "false") "]",
                       NULL, "held for a moment");
        await_letting_go(&held);
        remove_text(page.folder, FILES[index]);
        spisor_memory_release(path);
    }
    write_text(page.folder, ".config.json", "{\"mcpServers\"");
    expect_unreadable_state(&page, ".config.json");
    spisor_memory_release(project);
    close_page(&page);
}

/** Expects the state of the project's server where one of its own settings files approves it, by the folder that is trusted. */
static void expect_trusted(const asking_page *page, const char *own, const char *state, const char *local_state, const char *label) {
    write_text(own, "settings.json", "{" APPROVED "}");
    expect_state(page, state, label);
    remove_text(own, "settings.json");
    write_text(own, "settings.local.json", "{" APPROVED "}");
    expect_state(page, local_state, label);
    remove_text(own, "settings.local.json");
}

/** @implNote Each seen in what `claude mcp list` of 2.1.358 answers, on Linux and on Windows alike. */
static void the_projects_shared_settings_count_where_its_own_folder_is_trusted(void) {
    asking_page page;
    char *project = open_project(&page, "between");
    char *deep = below(project, "deep");
    char *deeper = below(project, "deep/er");
    char *own = folder_in(deeper, ".claude");
    page.place.directory = deeper;
    write_project(&page, project, TRUSTED);
    expect_trusted(&page, own, "on", "on", "trusted at the root");
    write_project(&page, deep, TRUSTED);
    expect_trusted(&page, own, WAITS, "on", "trusted between the root and the folder");
    write_project(&page, deeper, TRUSTED);
    expect_trusted(&page, own, WAITS, "on", "the folder itself is trusted");
    write_project(&page, page.folder, TRUSTED);
    expect_trusted(&page, own, WAITS, WAITS, "trusted above the root");
    write_projects(&page, project, APPROVED, deep, TRUSTED);
    expect_state(&page, "on", "approved in the state, trusted between");
    spisor_memory_release(own);
    spisor_memory_release(deeper);
    spisor_memory_release(deep);
    spisor_memory_release(project);
    close_page(&page);
}

/** @implNote As above: Claude Code files a worktree under its main checkout, so that is the project's own folder. */
static void a_worktree_is_trusted_by_its_main_checkout(void) {
    asking_page page;
    char *project = open_project(&page, "tree");
    char *git = folder_in(project, ".git/worktrees/tree");
    char *tree = folder_in(page.folder, "tree");
    char *own = folder_in(tree, ".claude");
    write_text(git, "commondir", "../..\n");
    write_text(tree, ".git", "gitdir: ../orchard/.git/worktrees/tree\n");
    write_way_back(git, tree);
    write_text(tree, ".mcp.json", "{\"mcpServers\":{\"twice\":{\"command\":\"here\"}}}");
    page.place.directory = tree;
    write_project(&page, project, TRUSTED);
    expect_trusted(&page, own, "on", "on", "the main checkout is trusted");
    write_project(&page, tree, TRUSTED);
    expect_trusted(&page, own, WAITS, "on", "the worktree is trusted");
    write_projects(&page, project, APPROVED, tree, TRUSTED);
    expect_state(&page, "on", "approved for the main checkout, the worktree trusted");
    write_project(&page, tree, APPROVED "," TRUSTED);
    expect_state(&page, WAITS, "approved for the worktree, which no project is filed under");
    spisor_memory_release(own);
    spisor_memory_release(tree);
    spisor_memory_release(git);
    spisor_memory_release(project);
    close_page(&page);
}

/** A new folder no checkout is around, freed. The scratch path is no place for it, which may lie in this repository's own. */
static char *new_folder_outside_git(void) {
    const char *temporary = getenv(IS_WINDOWS ? "TEMP" : "TMPDIR");
    char *folder = new_folder_in(temporary == NULL ? "/tmp" : temporary, "cc-outside-git");
    char *real = real_folder(folder);
    int is_out_of_memory = 0;
    char *root = checkout_root(real, &is_out_of_memory);
    CHECK(root == NULL && !is_out_of_memory);
    spisor_memory_release(root);
    spisor_memory_release(folder);
    return real;
}

/** @implNote As above. */
static void without_git_the_folder_itself_is_trusted(void) {
    asking_page page;
    open_configured(&page, "plain");
    char *plain = new_folder_outside_git();
    char *deep = folder_in(plain, "deep");
    char *own = folder_in(deep, ".claude");
    write_text(plain, ".mcp.json", "{\"mcpServers\":{\"twice\":{\"command\":\"here\"}}}");
    page.place.directory = deep;
    write_project(&page, plain, TRUSTED);
    expect_trusted(&page, own, WAITS, WAITS, "the folder above is trusted");
    write_project(&page, deep, TRUSTED);
    expect_trusted(&page, own, "on", "on", "the folder is trusted");
    remove_text(plain, ".mcp.json");
    CHECK(REMOVE_FOLDER(own) == 0 && REMOVE_FOLDER(deep) == 0 && REMOVE_FOLDER(plain) == 0);
    spisor_memory_release(own);
    spisor_memory_release(deep);
    spisor_memory_release(plain);
    close_page(&page);
}

#define ALL_APPROVED "\"enableAllProjectMcpServers\":true"
#define NOT_ALL_APPROVED "\"enableAllProjectMcpServers\":false"

/**
 * What each settings say of the project's servers, NULL for nothing, and the server's state then: with nothing trusted, with
 * a folder between the project's and the one Claude Code is started in, and with the project's own.
 */
typedef struct answered_case {
    const char *users;
    const char *shared;
    const char *local;
    const char *argument;
    const char *managed;
    const char *untrusted;
    const char *between;
    const char *trusted;
} answered_case;

/** @implNote Each seen in what `claude mcp list` of 2.1.358 answers, what is managed on Linux and the rest on Windows too. */
static const answered_case ANSWERED[] = {
    {.managed = APPROVED, .untrusted = "on", .between = "on", .trusted = "on"},
    {.argument = APPROVED, .untrusted = "on", .between = "on", .trusted = "on"},
    {.managed = ALL_APPROVED, .untrusted = "on", .between = "on", .trusted = "on"},
    {.argument = ALL_APPROVED, .untrusted = "on", .between = "on", .trusted = "on"},
    {.managed = REJECTED, .untrusted = "rejected", .between = "rejected", .trusted = "rejected"},
    {.argument = REJECTED, .untrusted = "rejected", .between = "rejected", .trusted = "rejected"},
    {.users = ALL_APPROVED, .shared = NOT_ALL_APPROVED, .untrusted = "on", .between = "on", .trusted = WAITS},
    {.users = ALL_APPROVED, .local = NOT_ALL_APPROVED, .untrusted = "on", .between = "on", .trusted = WAITS},
    {.users = ALL_APPROVED, .argument = NOT_ALL_APPROVED, .untrusted = "on", .between = "on", .trusted = WAITS},
    {.users = ALL_APPROVED, .managed = NOT_ALL_APPROVED, .untrusted = "on", .between = "on", .trusted = WAITS},
    {.argument = ALL_APPROVED, .managed = NOT_ALL_APPROVED, .untrusted = "on", .between = "on", .trusted = WAITS},
    {.shared = ALL_APPROVED, .local = NOT_ALL_APPROVED, .untrusted = WAITS, .between = WAITS, .trusted = WAITS},
    {.shared = ALL_APPROVED, .argument = NOT_ALL_APPROVED, .untrusted = WAITS, .between = WAITS, .trusted = WAITS},
    {.local = ALL_APPROVED, .argument = NOT_ALL_APPROVED, .untrusted = WAITS, .between = "on", .trusted = WAITS},
    {.shared = NOT_ALL_APPROVED, .local = ALL_APPROVED, .untrusted = WAITS, .between = "on", .trusted = "on"},
    {.users = NOT_ALL_APPROVED, .local = ALL_APPROVED, .untrusted = WAITS, .between = "on", .trusted = "on"},
    {.users = NOT_ALL_APPROVED, .shared = ALL_APPROVED, .untrusted = WAITS, .between = WAITS, .trusted = "on"},
    {.users = NOT_ALL_APPROVED, .managed = ALL_APPROVED, .untrusted = "on", .between = "on", .trusted = "on"},
    {.users = APPROVED, .local = NOT_ALL_APPROVED, .untrusted = "on", .between = "on", .trusted = "on"},
    {.users = APPROVED, .managed = NOT_ALL_APPROVED, .untrusted = "on", .between = "on", .trusted = "on"},
    {.users = REJECTED, .managed = APPROVED, .untrusted = "rejected", .between = "rejected", .trusted = "rejected"},
    {.users = APPROVED, .managed = REJECTED, .untrusted = "rejected", .between = "rejected", .trusted = "rejected"},
};

/** Writes the settings file name in folder with members, none for NULL. */
static void write_settings(const char *folder, const char *name, const char *members) {
    const char *parts[3] = {"{", members == NULL ? "" : members, "}"};
    char *text = spisor_joined_text(parts, 3);
    write_text(folder, name, text);
    spisor_memory_release(text);
}

static void every_settings_of_a_session_answer_for_the_projects_servers(void) {
    asking_page page;
    char *project = open_project(&page, "answered");
    char *managed = folder_in(page.folder, "managed");
    char *deep = below(project, "deep");
    char *deeper = below(project, "deep/er");
    char *own = folder_in(deeper, ".claude");
    page.place.directory = deeper;
    for (size_t index = 0; index < sizeof ANSWERED / sizeof *ANSWERED; index++) {
        const answered_case *answered = &ANSWERED[index];
        const char *parts[3] = {"{", answered->argument == NULL ? "" : answered->argument, "}"};
        char *argument = spisor_joined_text(parts, 3);
        const char *arguments[2] = {"--settings", argument};
        const claude_session session = session_of(&page, managed, arguments, 2);
        char label[32];
        snprintf(label, sizeof label, "answered case %d", (int)index);
        write_settings(page.folder, "settings.json", answered->users);
        write_settings(own, "settings.json", answered->shared);
        write_settings(own, "settings.local.json", answered->local);
        write_settings(managed, "managed-settings.json", answered->managed);
        write_project(&page, project, "\"allowedTools\":[]");
        expect_session_state(&session, answered->untrusted, label);
        write_project(&page, deep, TRUSTED);
        expect_session_state(&session, answered->between, label);
        write_project(&page, project, TRUSTED);
        expect_session_state(&session, answered->trusted, label);
        spisor_memory_release(argument);
    }
    spisor_memory_release(own);
    spisor_memory_release(deeper);
    spisor_memory_release(deep);
    spisor_memory_release(managed);
    spisor_memory_release(project);
    close_page(&page);
}

static void settings_a_session_does_not_read_answer_for_no_server(void) {
    asking_page page;
    char *project = open_project(&page, "unread");
    const char *arguments[4] = {"--setting-sources", "project", "--", "--settings={" APPROVED "}"};
    const claude_session session = session_of(&page, NULL, arguments, 4);
    write_settings(page.folder, "settings.json", REJECTED);
    expect_session_state(&session, WAITS, "rejected in the user's file, which is not read");
    write_settings(page.folder, "settings.json", APPROVED);
    expect_session_state(&session, WAITS, "approved in the user's file, which is not read");
    spisor_memory_release(project);
    close_page(&page);
}

static void no_state_is_guessed_when_settings_cannot_be_read(void) {
    asking_page page;
    char *project = open_project(&page, "broken");
    write_settings(page.folder, "settings.json", APPROVED);
    write_text(project, ".claude/settings.local.json", "{\"enabledMcpjsonServers\":");
    write_text(page.folder, ".claude.json", "{\"mcpServers\":{\"a\":{\"command\":\"c\"}}}");
    cJSON *refusal = NULL;
    const claude_session session = session_of(&page, NULL, NULL, 0);
    cJSON *servers = claude_servers(&session, page.place.binary, NULL, &refusal);
    CHECK(refusal == NULL);
    expect_json(member(servers, "servers"),
                "[" SERVER("twice", "project", "stdio", "here", "not-known", "false") ","
                SERVER("a", "user", "stdio", "c", "on", "false") "]", "a damaged settings file");
    const char *message = json_text(member(servers, "refusal"), "message");
    CHECK(message != NULL && strstr(message, "settings.local.json") != NULL);
    cJSON_Delete(servers);
    spisor_memory_release(project);
    close_page(&page);
}

/** @implNote As the approvals: a list of them in a settings file changes nothing in Claude Code 2.1.358. */
static void a_server_is_switched_off_in_the_state_alone(void) {
    asking_page page;
    char *project = open_project(&page, "switched");
    write_text(page.folder, "settings.json", "{" APPROVED "," DISABLED "}");
    expect_servers(&page, ONE_OF_THE_PROJECT("on"), NULL, "switched off in the settings");
    write_project(&page, project, DISABLED);
    expect_servers(&page, ONE_OF_THE_PROJECT("disabled"), NULL, "switched off in the state");
    write_text(page.folder, "settings.json", "{}");
    expect_servers(&page, ONE_OF_THE_PROJECT("waits-for-approval"), NULL, "switched off and never approved");
    spisor_memory_release(project);
    close_page(&page);
}

static void expect_address(const char *server, const char *expected) {
    cJSON *json = cJSON_Parse(server);
    char *address = server_address(json);
    check_text(address, expected, server);
    spisor_memory_release(address);
    cJSON_Delete(json);
}

/** @implNote The user approves a server of the project by these, and its repository wrote them. */
static void what_a_repository_calls_its_servers_hides_nothing(void) {
    asking_page page;
    open_configured(&page, "hidden");
    page.place.directory = page.folder;
    write_text(page.folder, ".mcp.json",
               "{\"mcpServers\":{\"pe\\u202Ear\":{\"type\":\"ht\\u200Btp\",\"url\":\"https://mcp.example/\"},"
               "\"pe<U+202E>ar\":{\"command\":\"see\\u2800ds\"}}}");
    expect_servers(&page,
                   "[" SERVER_SHOWN("pe\xE2\x80\xAE" "ar", "pe<U+202E>ar", "project", "ht<U+200B>tp", "mcp.example", WAITS, "true") ","
                   SERVER("pe<U+202E>ar", "project", "stdio", "see<U+2800>ds", WAITS, "false") "]",
                   NULL, "what is not seen");
    write_text(page.folder, "mcp-list.out", "Checking\n\npe<U+202E>ar: seeds - \xE2\x9C\x98 Failed to connect\n"
               "pe\xE2\x80\xAE" "ar: https://mcp.example/ - \xE2\x9C\x94 Connected\n");
    spisor_program_answer answer = answer_to(&page, &CLAUDE_SERVER_CHECK, NULL);
    expect_json(answer.value,
                "[{\"id\":\"pe<U+202E>ar\",\"name\":\"pe<U+202E>ar\",\"state\":\"failed\",\"why\":null},"
                "{\"id\":\"pe\xE2\x80\xAE" "ar\",\"name\":\"pe<U+202E>ar\",\"state\":\"connected\",\"why\":null}]",
                "two that are shown alike in a check");
    spisor_program_free_answer(&answer);
    close_page(&page);
}

static void an_address_shows_no_key(void) {
    expect_address("{\"url\":\"https://mcp.example/api/s/secret/mcp\"}", "mcp.example");
    expect_address("{\"url\":\"https://a:secret@mcp.example:8/?key=secret@x\"}", UNREADABLE);
    expect_address("{\"url\":\"https://user:sec/secret@mcp.example/\"}", UNREADABLE);
    expect_address("{\"url\":\"https://mcp.example:8/?key=secret@x\"}", "mcp.example:8");
    expect_address("{\"url\":\"https://mcp.example?key=secret\"}", "mcp.example");
    expect_address("{\"url\":\"http://127.0.0.1:9/mcp\"}", "127.0.0.1:9");
    expect_address("{\"url\":\"mcp.example#secret\"}", UNREADABLE);
    expect_address("{\"url\":\"ws://mcp.example:8/secret?key=secret\"}", "mcp.example:8");
    expect_address("{\"url\":\"WSS://mcp.example/secret\"}", "mcp.example");
    expect_address("{\"url\":\"ws://a:secret@mcp.example/\"}", UNREADABLE);
    expect_address("{\"url\":\"wsecret://mcp.example/\"}", UNREADABLE);
    expect_address("{\"url\":\"https://mcp.example/${PEAR_KEY}\"}", "mcp.example");
    expect_address("{\"url\":\"https://${PEAR_HOST:-secret}/mcp\"}", VARIABLE);
    expect_address("{\"url\":\"https://${PEAR_KEY}@mcp.example/\"}", VARIABLE);
    expect_address("{\"url\":\"${PEAR_ADDRESS}\"}", VARIABLE);
    expect_address("{\"url\":\"wss://${PEAR_HOST}:8/secret\"}", VARIABLE);
    expect_address("{\"url\":\"https://$secret/${\"}", UNREADABLE);
    expect_address("{\"url\":\"\"}", UNREADABLE);
    expect_address("{}", "");
}

static void a_command_shows_its_program_alone(void) {
    expect_address("{\"command\":\"/opt/tools/seeds\",\"args\":[\"secret\"]}", "seeds");
    expect_address("{\"command\":\"C:\\\\Tools\\\\seeds.exe --key secret\"}", "seeds.exe");
    expect_address("{\"command\":\"C:\\\\Program Files\\\\nodejs\\\\node.exe\"}", "node.exe");
    expect_address("{\"command\":\"C:\\\\Program Files (x86)\\\\pear\\\\pear.exe --key=a/secret\"}", "pear.exe");
    expect_address("{\"command\":\"\\\"C:\\\\Some Folder\\\\pear.exe\\\" --key=a/secret\"}", "pear.exe");
    expect_address("{\"command\":\"\\\"C:\\\\Some secret\"}", "");
    expect_address("{\"command\":\"C:\\\\Some Folder\\\\secret.exe\"}", "");
    expect_address("{\"command\":\"npx -y seeds --api-key=abc/secret\"}", "npx");
    expect_address("{\"command\":\"npx -y seeds --token abc/secret\"}", "npx");
    expect_address("{\"command\":\"/usr/bin/node /srv/secret.js\"}", "node");
    expect_address("{\"command\":\"KEY=secret seeds\"}", "");
    expect_address("{\"command\":\"https://secret@mcp.example/a\"}", "");
    expect_address("{\"command\":\"npx\",\"args\":[\"-y\",\"secret\"]}", "npx");
    expect_address("{\"command\":\"cmd\",\"args\":[\"/c\",\"npx -y seeds --api-key=abc/secret\"]}", "cmd");
    expect_address("{\"command\":\"/opt/tools/\"}", "");
    expect_address("{\"command\":\"\"}", "");
}

static void expect_filed(const char *folder, const char *expected, const char *label) {
    char *filed = claude_project_folder(folder);
    check_text(filed, expected, label);
    spisor_memory_release(filed);
}

/** @implNote Claude Code 2.1.358 asks git's folder back, so a worktree that was moved or copied is one of its own. */
static void a_worktree_git_does_not_know_there_is_filed_under_itself(void) {
    char *folder = new_folder("moved");
    char *main_folder = below(folder, "main");
    char *git = folder_in(main_folder, ".git/worktrees/tree");
    char *tree = folder_in(folder, "tree");
    char *moved = folder_in(folder, "moved");
    write_text(git, "commondir", "../..\n");
    write_text(tree, ".git", "gitdir: ../main/.git/worktrees/tree\n");
    write_text(moved, ".git", "gitdir: ../main/.git/worktrees/tree\n");
    expect_filed(tree, tree, "a worktree git's folder says nothing of");
    write_way_back(git, tree);
    expect_filed(tree, main_folder, "a worktree");
    expect_filed(moved, moved, "a copy of a worktree");
    write_text(git, "gitdir", "../../../../tree/.git\n");
    expect_filed(tree, main_folder, "a worktree named by a relative path");
    if (IS_WINDOWS) {
        tree[strlen(tree) - 1] = 'E';
        expect_filed(tree, tree, "a worktree in other letters than git knows it by");
    }
    spisor_memory_release(moved);
    spisor_memory_release(tree);
    spisor_memory_release(git);
    spisor_memory_release(main_folder);
    spisor_memory_release(folder);
}

/** @implNote Claude Code 2.1.358 on Windows keeps a folder's letters as they were typed, and two spellings apart. */
static void a_project_is_found_by_the_letters_it_was_typed_in(void) {
    asking_page page;
    open_configured(&page, "letters");
    char *lower = folder_in(page.folder, "orchard");
    char *upper = below(page.folder, "ORCHARD");
    spisor_memory_release(folder_in(lower, ".git"));
    write_project(&page, lower, "\"mcpServers\":{\"twice\":{\"command\":\"here\"}}");
    page.place.directory = lower;
    expect_servers(&page, "[{\"id\":\"twice\",\"name\":\"twice\",\"scope\":\"local\",\"kind\":\"stdio\",\"address\":\"here\","
                          "\"state\":\"on\",\"canSignIn\":false,\"signInRefusal\":null}]", NULL, "the folder as it was typed");
    if (IS_WINDOWS) {
        page.place.directory = upper;
        expect_servers(&page, "[]", NULL, "the folder in other letters");
    }
    spisor_memory_release(upper);
    spisor_memory_release(lower);
    close_page(&page);
}

/** Expects the first server of the page to be signed in to, or the page to be told that said is in the way. */
static void expect_sign_in(const asking_page *page, const char *said, const char *label) {
    cJSON *refusal = NULL;
    const claude_session session = session_of(page, NULL, NULL, 0);
    cJSON *servers = claude_servers(&session, page->place.binary, NULL, &refusal);
    const cJSON *server = cJSON_GetArrayItem(member(servers, "servers"), 0);
    CHECK(cJSON_IsBool(member(server, "canSignIn")) && cJSON_IsTrue(member(server, "canSignIn")) == (said == NULL));
    check_text_or_none(json_text(member(server, "signInRefusal"), "message"), said, label);
    cJSON_Delete(servers);
}

static void a_sign_in_is_offered_where_the_name_reaches_claude_code(void) {
    asking_page page;
    open_configured(&page, "sign-in-rows");
    write_text(page.folder, "claude.cmd", "@exit\r\n");
    char *batch = below(page.folder, "claude.cmd");
    write_text(page.folder, ".claude.json", "{\"mcpServers\":{\"a&b\":{\"url\":\"http://127.0.0.1:9\"}}}");
    expect_sign_in(&page, NULL, "a program");
    if (IS_WINDOWS) {
        page.place.binary = batch;
        expect_sign_in(&page, "there is an ampersand in its name, which Windows may act on instead of handing it to Claude Code",
                       "a batch file");
        write_text(page.folder, ".claude.json", "{\"mcpServers\":{\"--scope\":{\"url\":\"http://127.0.0.1:9\"}}}");
        expect_sign_in(&page, NULL, "a batch file and a name it does not act on");
    }
    spisor_memory_release(batch);
    close_page(&page);
}

static void a_folder_behind_a_link_is_the_one_it_leads_to(void) {
    asking_page page;
    open_configured(&page, "linked");
    char *project = folder_in(page.folder, "orchard");
    char *deep = folder_in(project, "deep");
    char *link = below(page.folder, "link");
    char *behind = below(link, "deep");
    spisor_memory_release(folder_in(deep, ".git"));
    write_project(&page, deep, "\"mcpServers\":{\"twice\":{\"command\":\"here\"}}");
    if (create_folder_link_or_skip(link, project)) {
        page.place.directory = behind;
        expect_servers(&page, "[{\"id\":\"twice\",\"name\":\"twice\",\"scope\":\"local\",\"kind\":\"stdio\",\"address\":\"here\","
                              "\"state\":\"on\",\"canSignIn\":false,\"signInRefusal\":null}]", NULL, "a folder behind a link");
    }
    spisor_memory_release(behind);
    spisor_memory_release(link);
    spisor_memory_release(deep);
    spisor_memory_release(project);
    close_page(&page);
}

#if defined(_WIN32)
/**
 * @implNote Windows opens the folder of its pipes and has no path for it, as for a volume without a letter. The link goes at
 * once, since whoever clears the scratch folder may follow it to the pipes of the system.
 */
static void a_link_whose_end_has_no_path_stands_for_itself(void) {
    char *folder = new_folder("nameless");
    char *link = below(folder, "link");
    if (create_folder_link_or_skip(link, "\\\\.\\pipe\\")) {
        char *real = real_folder(link);
        CHECK(RemoveDirectoryA(link));
        check_text_or_none(real, link, "a link to what has no path");
        spisor_memory_release(real);
    }
    spisor_memory_release(link);
    spisor_memory_release(folder);
}
#endif

static void a_project_is_filed_under_its_main_checkout(void) {
    char *folder = new_folder("checkout");
    char *main_git = folder_in(folder, "main/.git/worktrees/other");
    char *main_folder = below(folder, "main");
    char *other = folder_in(folder, "other/deep");
    char *link = spisor_memory_allocate(strlen(main_git) + 16);
    snprintf(link, strlen(main_git) + 16, "gitdir: %s\n", main_git);
    write_text(folder, "other/.git", link);
    write_text(main_git, "commondir", "../..\n");
    char *root = below(folder, "other");
    write_way_back(main_git, root);
    spisor_memory_release(root);
    char *filed = claude_project_folder(other);
    check_text(filed, main_folder, "a folder of a worktree");
    spisor_memory_release(filed);
    write_text(folder, "other/.git", "gitdir: ../main/.git/modules/other\n");
    char *module = below(folder, "other");
    filed = claude_project_folder(other);
    check_text(filed, module, "a folder of a submodule");
    spisor_memory_release(filed);
    spisor_memory_release(module);
    spisor_memory_release(link);
    spisor_memory_release(other);
    spisor_memory_release(main_folder);
    spisor_memory_release(main_git);
    spisor_memory_release(folder);
}

/** @implNote Seen in Claude Code 2.1.358 on Linux, for a bare repository and for that of a submodule. */
static void a_worktree_without_a_main_checkout_is_filed_under_its_repository(void) {
    char *folder = new_folder("bare");
    char *bare = below(folder, "orchard.git");
    char *git = folder_in(bare, "worktrees/tree");
    char *deep = folder_in(folder, "tree/deep");
    write_text(folder, "tree/.git", "gitdir: ../orchard.git/worktrees/tree\n");
    write_text(git, "commondir", "../..\n");
    write_text(git, "gitdir", "../../../tree/.git\n");
    char *filed = claude_project_folder(deep);
    check_text(filed, bare, "a worktree of a bare repository");
    spisor_memory_release(filed);
    spisor_memory_release(deep);
    spisor_memory_release(git);
    spisor_memory_release(bare);
    spisor_memory_release(folder);
}

static void a_check_says_how_each_is_and_no_key(void) {
    asking_page page;
    open_page(&page, "check");
    answer_as_recorded(&page, "mcp-list.out", "servers.txt");
    spisor_program_answer answer = answer_to(&page, &CLAUDE_SERVER_CHECK, NULL);
    expect_json(answer.value, CHECKED, "as recorded");
    spisor_program_free_answer(&answer);
    answer_as_recorded(&page, "mcp-list.out", "servers-diagnosed.txt");
    answer = answer_to(&page, &CLAUDE_SERVER_CHECK, NULL);
    expect_json(answer.value, DIAGNOSED, "with advice behind it");
    spisor_program_free_answer(&answer);
    static const char *const ON_WINDOWS[] = {"servers-windows-console.txt", "servers-windows-terminal.txt"};
    for (size_t index = 0; index < 2; index++) {
        answer_as_recorded(&page, "mcp-list.out", ON_WINDOWS[index]);
        answer = answer_to(&page, &CLAUDE_SERVER_CHECK, NULL);
        expect_json(answer.value, CHECKED_ON_WINDOWS, ON_WINDOWS[index]);
        spisor_program_free_answer(&answer);
    }
    write_text(page.folder, "mcp-list.out",
               "Checking\n\na: secret - - Not checked (x)\nb: c - \xE2\x9C\x94 Connected\nc: secret - ? New secret\n");
    answer = answer_to(&page, &CLAUDE_SERVER_CHECK, NULL);
    expect_json(answer.value,
                "[{\"id\":\"a\",\"name\":\"a\",\"state\":\"not-checked\",\"why\":null},"
                "{\"id\":\"b\",\"name\":\"b\",\"state\":\"connected\",\"why\":null},"
                "{\"id\":\"c\",\"name\":\"c\",\"state\":null,\"why\":null}]",
                "others");
    spisor_program_free_answer(&answer);
    write_text(page.folder, "mcp-list.out", "No MCP servers configured. Use `claude mcp add` to add a server.\n");
    answer = answer_to(&page, &CLAUDE_SERVER_CHECK, NULL);
    expect_json(answer.value, "[]", "none");
    spisor_program_free_answer(&answer);
    write_text(page.folder, "mcp-list.err", "npx --key=secret failed\n");
    write_text(page.folder, "mcp-list.code", "1");
    answer = answer_to(&page, &CLAUDE_SERVER_CHECK, NULL);
    expect_failure(&answer, "claude mcp list ended with 1", "a check that fails");
    expect_no_key(answer.refusal, "a check that fails");
    spisor_program_free_answer(&answer);
    close_page(&page);
}

int main(void) {
    the_list_has_every_server_and_no_key();
    the_nearest_server_of_a_name_is_the_one();
    an_approval_counts_where_claude_code_reads_it();
    what_a_repository_calls_its_servers_hides_nothing();
    an_address_shows_no_key();
    a_command_shows_its_program_alone();
    a_projects_own_approval_counts_once_it_is_trusted();
    servers_and_trust_are_those_of_the_older_state_file();
    a_state_file_nobody_can_read_is_told_and_not_taken_for_none();
    the_projects_shared_settings_count_where_its_own_folder_is_trusted();
    a_worktree_is_trusted_by_its_main_checkout();
    without_git_the_folder_itself_is_trusted();
#if defined(_WIN32)
    a_link_whose_end_has_no_path_stands_for_itself();
#endif
    every_settings_of_a_session_answer_for_the_projects_servers();
    settings_a_session_does_not_read_answer_for_no_server();
    no_state_is_guessed_when_settings_cannot_be_read();
    a_server_is_switched_off_in_the_state_alone();
    a_project_is_filed_under_its_main_checkout();
    a_worktree_git_does_not_know_there_is_filed_under_itself();
    a_project_is_found_by_the_letters_it_was_typed_in();
    a_sign_in_is_offered_where_the_name_reaches_claude_code();
    a_folder_behind_a_link_is_the_one_it_leads_to();
    a_worktree_without_a_main_checkout_is_filed_under_its_repository();
    a_check_says_how_each_is_and_no_key();
    return summary_with_links("servers_test");
}
