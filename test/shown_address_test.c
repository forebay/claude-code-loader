#include "asking.h"
#include "shown_address.h"

/** @file No key of a marketplace's address is shown, neither in its name nor in what somebody says of it. */

#define UNREADABLE "an address that cannot be read"

static void expect_shown(const char *address, const char *expected) {
    char *shown = shown_address(address);
    check_text(shown, expected, address);
    spisor_memory_release(shown);
}

static void an_address_is_shown_without_what_may_be_a_key(void) {
    expect_shown("https://git.example/tools.git", "https://git.example/tools.git");
    expect_shown("  HTTPS://user:key@git.example:8443/tools?token=key#key", "HTTPS://git.example:8443/tools");
    expect_shown("https://key@git.example/tools", "https://git.example/tools");
    expect_shown("ssh://git@git.example/tools", "ssh://git.example/tools");
    expect_shown("git@git.example:orchard/tools.git#key", "git.example:orchard/tools.git");
    expect_shown("git@git.example:orchard/tools@v1", "git.example:orchard/tools@v1");
    expect_shown("user:key@git.example/tools", "git.example/tools");
    expect_shown("orchard/tools", "orchard/tools");
    expect_shown("orchard/tools@v1", "orchard/tools@v1");
    expect_shown("orchard/tools#v1", "orchard/tools");
}

static void what_follows_the_last_part_of_an_address_with_a_scheme_is_not_shown(void) {
    expect_shown("https://git.example/orchard/tools;token=key", "https://git.example/orchard/tools");
    expect_shown("https://git.example/orchard/tools&token=key", "https://git.example/orchard/tools");
    expect_shown("https://git.example/orchard/tools;token=key&other=key?third#fourth", "https://git.example/orchard/tools");
    expect_shown("https://git.example;token=key", "https://git.example");
    expect_shown("https://git.example/a;b/tools", "https://git.example/a;b/tools");
    expect_shown("https://user:key@git.example/tools;token=key", "https://git.example/tools");
    expect_shown("git@git.example:orchard/r&d", "git.example:orchard/r&d");
    expect_shown("orchard/r&d@v1", "orchard/r&d@v1");
    expect_shown("./r&d;old", "./r&d;old");
}

static void a_folder_is_shown_whole(void) {
    static const char *const FOLDERS[] = {"./tools", "../c#/tools", "~/tools", "/home/me@work/tools", "C:\\c#\\me@work", "C:/tools", ".", "~"};
    for (size_t index = 0; index < sizeof FOLDERS / sizeof *FOLDERS; index++) {
        expect_shown(FOLDERS[index], FOLDERS[index]);
    }
}

static void where_a_key_ends_in_no_sure_place_nothing_is_shown(void) {
    static const char *const ADDRESSES[] = {"https://user:k/ey@git.example/tools", "https://user:k#ey@git.example", "https://user:k?ey@git.example",
                                            "https://user:k@e/y@git.example",      "user:k/ey@git.example:tools", "https:/user:key@git.example",
                                            "//user:key@git.example/tools",        "https://key@",                "https://"};
    for (size_t index = 0; index < sizeof ADDRESSES / sizeof *ADDRESSES; index++) {
        expect_shown(ADDRESSES[index], UNREADABLE);
    }
}

static void expect_hidden(const char *text, const char *address, const char *expected) {
    char *shown = NULL;
    CHECK(hide_in_text(text, address, &shown));
    check_text_or_none(shown, expected, text);
    spisor_memory_release(shown);
}

static void what_is_said_of_an_address_repeats_no_key(void) {
    static const char *const ADDRESS = "https://user:k%40ey@git.example/tools?token=other#third";
    expect_hidden("cannot clone https://user:k%40ey@git.example/tools?token=other#third, twice: "
                  "https://user:k%40ey@git.example/tools?token=other#third",
                  ADDRESS, "cannot clone https://git.example/tools, twice: https://git.example/tools");
    expect_hidden("cannot reach https://user:k%40ey@git.example/tools/info", ADDRESS, "cannot reach https://git.example/tools/info");
    expect_hidden("the host is not there", ADDRESS, "the host is not there");
    expect_hidden("the key k%40ey is wrong", ADDRESS, NULL);
    expect_hidden("the key k@ey is wrong", ADDRESS, NULL);
    expect_hidden("the key %6Bather is k%40%65y", ADDRESS, NULL);
    expect_hidden("nobody is called user", ADDRESS, NULL);
    expect_hidden("other is no token", ADDRESS, NULL);
    expect_hidden("nothing is called third", ADDRESS, NULL);
    expect_hidden("git does not know git@git.example:tools", "git@git.example:tools", "git does not know git.example:tools");
    expect_hidden("not found: orchard/tools", "orchard/tools", "not found: orchard/tools");
    expect_hidden("no such folder", "https://user:k/ey@git.example", NULL);
    static const char *const SIGNED = "https://git.example/tools;token=key&other=third";
    expect_hidden("cannot reach https://git.example/tools;token=key&other=third", SIGNED, "cannot reach https://git.example/tools");
    expect_hidden("the token key is wrong", SIGNED, NULL);
    expect_hidden("third is wrong", SIGNED, NULL);
}

int main(void) {
    an_address_is_shown_without_what_may_be_a_key();
    what_follows_the_last_part_of_an_address_with_a_scheme_is_not_shown();
    a_folder_is_shown_whole();
    where_a_key_ends_in_no_sure_place_nothing_is_shown();
    what_is_said_of_an_address_repeats_no_key();
    return check_summary("shown_address_test");
}
