// Exercises APIs required by the Ruby tracer in the packaged library.

#include <stdio.h>
#include <string.h>
#include <datadog/common.h>
#include <datadog/data-pipeline.h>

static int verify_observations(void) {
    ddog_TraceExporterConfig *config = NULL;
    ddog_trace_exporter_config_new(&config);
    ddog_TraceExporterError *error = ddog_trace_exporter_config_enable_observations(config);
    ddog_trace_exporter_config_free(config);
    if (error != NULL) {
        fprintf(stderr, "FAIL: could not enable exporter observations\n");
        ddog_trace_exporter_error_free(error);
        return 1;
    }

    ddog_TraceExporterObservations observations;
    memset(&observations, 0xff, sizeof(observations));
    ddog_TraceExporterResponse *response = NULL;
    error = ddog_trace_exporter_send_trace_chunks_observed(NULL, NULL, &response, &observations, NULL);
    int failed = error == NULL || response != NULL || observations.requests_count != 0 ||
        observations.bytes_sent != 0 || observations.status_code != 0;
    if (error != NULL) ddog_trace_exporter_error_free(error);
    if (response != NULL) ddog_trace_exporter_response_free(response);
    if (failed) fprintf(stderr, "FAIL: invalid observed send did not initialise its outputs\n");
    return failed;
}

#define V1_CHECK(expr, what)                                                       \
    do {                                                                           \
        ddog_TraceExporterError *err_ = (expr);                                    \
        if (err_ != NULL) {                                                        \
            fprintf(stderr, "FAIL: %s: %s\n", (what), err_->msg);                  \
            ddog_trace_exporter_error_free(err_);                                  \
            return 1;                                                              \
        }                                                                          \
    } while (0)

// Builds a V1 chunk through the native V1 API, then checks the observed V1 send
// consumes it and initialises its outputs on invalid input (no agent needed).
static int verify_v1_construction_and_send(void) {
    ddog_TracerTraceChunksV1 *chunks = NULL;
    V1_CHECK(ddog_tracer_trace_chunks_v1_new(1, &chunks), "create V1 chunks");

    ddog_TracerTraceChunkV1Fields chunk_fields = {
        .trace_id_low = 1,
        .trace_id_high = 0,
        .priority = 1,
        .has_priority = true,
        .origin = DDOG_CHARSLICE_C(""),
        .has_sampling_mechanism = false,
        .span_capacity = 1,
    };
    V1_CHECK(ddog_tracer_trace_chunks_v1_begin_chunk(chunks, &chunk_fields), "begin V1 chunk");
    V1_CHECK(ddog_tracer_trace_chunks_v1_set_attr_string(chunks, DDOG_CHARSLICE_C("_dd.p.dm"),
                                                         DDOG_CHARSLICE_C("-0")),
             "set V1 chunk attribute");

    ddog_TracerSpanV1Fields span_fields = {
        .service = DDOG_CHARSLICE_C("smoke"),
        .name = DDOG_CHARSLICE_C("smoke.test"),
        .resource = DDOG_CHARSLICE_C("smoke"),
        .span_type = DDOG_CHARSLICE_C(""),
        .env = DDOG_CHARSLICE_C(""),
        .version = DDOG_CHARSLICE_C(""),
        .component = DDOG_CHARSLICE_C(""),
        .span_id = 1,
        .parent_id = 0,
        .start = 1,
        .duration = 1,
        .error = false,
        .span_kind = 1,
    };
    ddog_TracerSpanV1 *span = NULL;
    V1_CHECK(ddog_tracer_span_v1_new(&span, &span_fields), "create V1 span");
    V1_CHECK(ddog_tracer_span_v1_set_attr_string(span, DDOG_CHARSLICE_C("k"), DDOG_CHARSLICE_C("v")),
             "set V1 span attribute");
    V1_CHECK(ddog_tracer_trace_chunks_v1_push_span(chunks, span), "push V1 span");

    ddog_TraceExporterObservations observations;
    memset(&observations, 0xff, sizeof(observations));
    ddog_TraceExporterResponse *response = NULL;
    // A NULL exporter is rejected; `chunks` is consumed either way.
    ddog_TraceExporterError *error = ddog_trace_exporter_send_trace_chunks_v1_observed(
        NULL, chunks, &response, &observations, NULL);
    int failed = error == NULL || response != NULL || observations.requests_count != 0 ||
        observations.bytes_sent != 0 || observations.status_code != 0;
    if (error != NULL) ddog_trace_exporter_error_free(error);
    if (response != NULL) ddog_trace_exporter_response_free(response);
    if (failed) fprintf(stderr, "FAIL: invalid observed V1 send did not initialise its outputs\n");
    return failed;
}

int main(void) {
    ddog_Vec_Tag tags = ddog_Vec_Tag_new();

    ddog_Vec_Tag_PushResult result =
        ddog_Vec_Tag_push(&tags, DDOG_CHARSLICE_C("test.key"), DDOG_CHARSLICE_C("test.value"));

    if (result.tag != DDOG_VEC_TAG_PUSH_RESULT_OK) {
        ddog_CharSlice msg = ddog_Error_message(&result.err);
        fprintf(stderr, "FAIL: ddog_Vec_Tag_push error: %.*s\n", (int)msg.len, msg.ptr);
        ddog_Error_drop(&result.err);
        ddog_Vec_Tag_drop(tags);
        return 1;
    }

    ddog_Vec_Tag_drop(tags);

    if (verify_observations() != 0) return 1;
    if (verify_v1_construction_and_send() != 0) return 1;

    printf("OK: libdatadog FFI smoke test passed\n");
    return 0;
}
