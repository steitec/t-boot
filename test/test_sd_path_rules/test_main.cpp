#include <SdPathRules.h>
#include <unity.h>

using namespace sdpath;

void setUp() {}
void tearDown() {}

static void expectVerdict(Verdict want, Verdict got) { TEST_ASSERT_EQUAL_INT(static_cast<int>(want), static_cast<int>(got)); }

void normalize_paths() {
    TEST_ASSERT_EQUAL_STRING("/tboot/spiffs", normalize("tboot//spiffs/").c_str());
    TEST_ASSERT_EQUAL_STRING("/", normalize("/").c_str());
    TEST_ASSERT_EQUAL_STRING("/", normalize("").c_str());
    TEST_ASSERT_EQUAL_STRING("/a/b", join("/a", "b").c_str());
    TEST_ASSERT_EQUAL_STRING("/b", join("/", "b").c_str());
}

void parent_and_base_name() {
    TEST_ASSERT_EQUAL_STRING("/a", parent("/a/b").c_str());
    TEST_ASSERT_EQUAL_STRING("/", parent("/a").c_str());
    TEST_ASSERT_EQUAL_STRING("b.bin", baseName("/a/b.bin").c_str());
}

void protected_paths() {
    TEST_ASSERT_TRUE(isProtected("/tboot"));
    TEST_ASSERT_TRUE(isProtected("/tboot/"));
    TEST_ASSERT_TRUE(isProtected("//tboot"));
    TEST_ASSERT_TRUE(isProtected("/TBoot/spiffs/slot1.bin"));
    TEST_ASSERT_FALSE(isProtected("/tbootx"));
    TEST_ASSERT_FALSE(isProtected("/maps/tboot"));
    TEST_ASSERT_FALSE(isProtected("/"));
}

void delete_rules() {
    expectVerdict(Verdict::Root, checkDelete("/"));
    expectVerdict(Verdict::Protected, checkDelete("/tboot/spiffs"));
    expectVerdict(Verdict::Ok, checkDelete("/maps/dark-matter-brown"));
}

void move_rules() {
    expectVerdict(Verdict::Protected, checkMove("/tboot", "/old"));
    expectVerdict(Verdict::Protected, checkMove("/x.bin", "/tboot"));
    expectVerdict(Verdict::IntoItself, checkMove("/a", "/a/b"));
    expectVerdict(Verdict::IntoItself, checkMove("/a", "/A"));
    expectVerdict(Verdict::SameFolder, checkMove("/a/x", "/a"));
    expectVerdict(Verdict::Ok, checkMove("/maps/dark-matter-brown", "/old"));
    expectVerdict(Verdict::Ok, checkMove("/ab", "/a"));
    expectVerdict(Verdict::Root, checkMove("/", "/a"));
}

void messages() {
    TEST_ASSERT_EQUAL_STRING("", message(Verdict::Ok));
    TEST_ASSERT_EQUAL_STRING("Protected: T-Boot backups", message(Verdict::Protected));
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(normalize_paths);
    RUN_TEST(parent_and_base_name);
    RUN_TEST(protected_paths);
    RUN_TEST(delete_rules);
    RUN_TEST(move_rules);
    RUN_TEST(messages);
    return UNITY_END();
}
