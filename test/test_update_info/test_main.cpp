#include <UpdateInfo.h>
#include <unity.h>

using namespace updateinfo;

void setUp() {}
void tearDown() {}

static const std::string kSha(64, 'a');
static std::string json(const std::string& version = "0.3.1", const std::string& size = "1400000",
                        const std::string& sha = kSha, const std::string& url = "https://example.org/t-boot.bin") {
    return "{\"layout\":2,\"version\":\"" + version + "\",\"size\":" + size + ",\"sha256\":\"" + sha + "\",\"url\":\"" +
           url + "\",\"notes\":\"- Fixed\",\"signature\":\"MEUC\"}";
}

void newer() {
    for (const char* running : {"0.3.0", "0.3.0-2-gabc1234", "0.3.0-dirty", "0.3.0-2-gabc1234-dirty", "0.2.9"})
        TEST_ASSERT_TRUE_MESSAGE(isNewer("0.3.1", running), running);
    TEST_ASSERT_TRUE(isNewer("0.10.0", "0.9.0"));
    TEST_ASSERT_TRUE(isNewer("1.0.0", "0.99.99"));
}
void not_newer() {
    for (const char* running : {"0.3.1", "0.3.1-2-gabc1234", "0.3.2", "0.4.0", "1.0.0"})
        TEST_ASSERT_FALSE_MESSAGE(isNewer("0.3.1", running), running);
    TEST_ASSERT_FALSE(isNewer("0.9.0", "0.10.0"));
}
void odd_versions() {
    for (const char* v : {"", "0.3", "0.3.x", "v0.3.1", "0.3.1.2", "-1.0.0", "0.3.1 ", "99999999999.0.0"}) {
        Version out;
        TEST_ASSERT_FALSE_MESSAGE(parseVersion(v, out), v);
        TEST_ASSERT_FALSE_MESSAGE(isNewer(v, "0.1.0"), v);
    }
    TEST_ASSERT_FALSE(isNewer("0.4.0-1-gabc1234", "0.3.0"));
    TEST_ASSERT_FALSE(isNewer("0.4.0", "unknown"));
}
void complete_answer() {
    Info i;
    TEST_ASSERT_TRUE(parse(json(), i));
    TEST_ASSERT_EQUAL(2, i.layout);
    TEST_ASSERT_EQUAL_STRING("0.3.1", i.version.c_str());
    TEST_ASSERT_EQUAL_UINT32(1400000, i.size);
    TEST_ASSERT_EQUAL_STRING("- Fixed", i.notes.c_str());
}
void answers_to_reject() {
    Info i;
    TEST_ASSERT_FALSE(parse("", i));
    TEST_ASSERT_FALSE(parse("<html><body>Welcome, please log in</body></html>", i));
    TEST_ASSERT_FALSE(parse("{}", i));
    TEST_ASSERT_FALSE(parse("[]", i));
    TEST_ASSERT_FALSE(parse(json().substr(0, 60), i));
    TEST_ASSERT_FALSE(parse(json("0.3.1", "0"), i));
    TEST_ASSERT_FALSE(parse(json("0.3.1", "-5"), i));
    TEST_ASSERT_FALSE(parse(json("0.3.1", "1572865"), i));
    TEST_ASSERT_FALSE(parse(json("0.3.1", "1400000", "abc"), i));
    TEST_ASSERT_FALSE(parse(json("0.3.1", "1400000", std::string(64, 'x')), i));
    TEST_ASSERT_FALSE(parse(json("0.3.1", "1400000", kSha, "http://example.org/a.bin"), i));
    TEST_ASSERT_FALSE(parse(json("latest"), i));
}
void signed_text() {
    Info i;
    TEST_ASSERT_TRUE(parse(json(), i));
    TEST_ASSERT_EQUAL_STRING(("t-boot-update\n2\n0.3.1\n1400000\n" + kSha + "\n").c_str(), signedText(i).c_str());
}

int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(newer);
    RUN_TEST(not_newer);
    RUN_TEST(odd_versions);
    RUN_TEST(complete_answer);
    RUN_TEST(answers_to_reject);
    RUN_TEST(signed_text);
    return UNITY_END();
}
