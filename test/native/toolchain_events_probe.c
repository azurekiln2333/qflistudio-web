/* Actual Android target branch: compile and link the real writer API only.
 * CI never executes this probe, and no test remap, sanitizer or execution
 * detail reaches shipping payloads. A successful link is not a runtime claim. */
#include "../../native/toolchain/events/qfli_accepted_frame.h"
#include "../../native/toolchain/events/qfli_frame_sink.h"
#include "../../native/toolchain/events/qfli_terminal_frame.h"
#include "../../native/toolchain/events/qfli_toolchain_events.h"
#include "../../native/toolchain/request/qfli_request_envelope.h"

#if !defined(__ANDROID__)
#error "The toolchain-events probe requires the actual Android target"
#endif
#if defined(__aarch64__) && defined(__x86_64__)
#error "The toolchain-events probe target is ambiguous"
#elif defined(__aarch64__)
#define PROBE_ABI "arm64-v8a"
#elif defined(__x86_64__)
#define PROBE_ABI "x86_64"
#else
#error "The toolchain-events probe requires actual arm64 or x86_64"
#endif

/* The lease abi must equal the driver's compiled ABI, so it comes from the
 * actual preset macro rather than a hardcoded target name. */
static const unsigned char probe_request[] =
    "{\"protocol\":\"qfli-toolchain/1\","
    "\"sessionId\":\"0123456789abcdef0123456789abcdef\","
    "\"lease\":{\"packageName\":\"a.b\",\"longVersionCode\":\"1\","
    "\"abi\":\"" PROBE_ABI "\",\"manifestSha256\":\""
    "0000000000000000000000000000000000000000000000000000000000000000\"}}";

int main(void)
{
    qfli_json_doc *doc = NULL;
    qfli_request_envelope envelope = {0};
    qfli_frame_sink sink = {-1, 0};
    qfli_toolchain_events events;
    struct timespec deadline = {0, 0};
    static const unsigned char text[] = {'x'};
    int status = 0;

    if (qfli_json_parse(probe_request, sizeof(probe_request) - 1u, &doc) !=
        QFLI_JSON_OK)
        return 1;
    if (qfli_request_envelope_check(doc, &envelope) != QFLI_REQUEST_ENVELOPE_OK)
        status = 2;
    /* No descriptor exists here: the probe links real signatures only and
     * expects the writer to refuse an unready sink before any syscall. */
    if (qfli_toolchain_events_init(&events, &sink, doc) !=
            QFLI_TOOLCHAIN_EVENTS_INVALID_STATE)
        status = 3;
    if (qfli_toolchain_events_write_accepted(&events, doc, &deadline) !=
            QFLI_TOOLCHAIN_EVENTS_INVALID_STATE)
        status = 4;
    if (qfli_toolchain_events_write_done(&events, doc, 2u, 0u, 0, &deadline) !=
            QFLI_TOOLCHAIN_EVENTS_INVALID_STATE)
        status = 5;
    if (qfli_toolchain_events_write_error(&events, doc, 2u,
            QFLI_TERMINAL_INTERNAL, text, sizeof(text), 1u, 0, &deadline) !=
            QFLI_TOOLCHAIN_EVENTS_INVALID_STATE)
        status = 6;
    /* Release must also be safe on a writer that never bound. */
    qfli_toolchain_events_release(&events);
    if (qfli_toolchain_events_write_accepted(&events, doc, &deadline) !=
            QFLI_TOOLCHAIN_EVENTS_INVALID_STATE)
        status = 7;
    qfli_toolchain_events_release(&events);
    qfli_json_free(doc);
    return status;
}
