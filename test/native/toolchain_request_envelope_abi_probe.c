/* Actual-target Android compile/link probe only. Never executed by CI.
 * These test expectations do not configure or reach the production checker. */
#include "../../native/toolchain/request/qfli_request_envelope.h"

#include <string.h>

#if !defined(__ANDROID__)
#error "Compile this probe with the actual Android NDK compiler target"
#elif defined(__aarch64__) && !defined(__x86_64__)
static const char expected_abi[] = "arm64-v8a";
#elif defined(__x86_64__) && !defined(__aarch64__)
static const char expected_abi[] = "x86_64";
#else
#error "Only actual Android arm64-v8a and x86_64 probe targets are supported"
#endif

static const unsigned char request[] =
    "{\"protocol\":\"qfli-toolchain/1\","
    "\"sessionId\":\"0123456789abcdef0123456789abcdef\","
    "\"lease\":{\"packageName\":\"a.b\",\"longVersionCode\":\"1\","
    "\"abi\":\"x86_64\",\"manifestSha256\":\""
    "0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef\"}}";

int main(void)
{
    qfli_json_doc *doc = NULL;
    qfli_request_envelope out = {0};
    qfli_request_envelope_result result;
    int correct;
    if (qfli_json_parse(request, sizeof(request) - 1u, &doc) != QFLI_JSON_OK)
        return 1;
    result = qfli_request_envelope_check(doc, &out);
    if (strcmp(expected_abi, "x86_64") == 0) {
        correct = result == QFLI_REQUEST_ENVELOPE_OK && out.abi != NULL &&
                  out.abi->kind == QFLI_JSON_STRING &&
                  out.abi->length == sizeof(expected_abi) - 1u &&
                  memcmp(out.abi->text, expected_abi, sizeof(expected_abi) - 1u) == 0;
    } else {
        correct = result == QFLI_REQUEST_ENVELOPE_PRE_REJECT &&
                  out.protocol == NULL && out.session_id == NULL &&
                  out.package_name == NULL && out.long_version_code == NULL &&
                  out.abi == NULL && out.manifest_sha256 == NULL;
    }
    qfli_json_free(doc);
    return correct ? 0 : 2;
}
