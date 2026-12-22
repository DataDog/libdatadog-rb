// Exercises APIs required by the Ruby tracer in the packaged library.

#include <stdbool.h>
#include <stdint.h>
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

// Reports and frees `err`; returns 1 if there was one.
static int failed_call(ddog_TraceExporterError *err, const char *what) {
    if (err == NULL) return 0;
    fprintf(stderr, "FAIL: %s: %s\n", what, err->msg);
    ddog_trace_exporter_error_free(err);
    return 1;
}

// Configures a builder the way the Ruby tracer needs for V1, without building or sending.
static int verify_v1_builder(void) {
    ddog_TraceExporterBuilder_ForkSafeRuntime *builder = NULL;
    ddog_trace_exporter_builder_new(&builder);
    if (builder == NULL) {
        fprintf(stderr, "FAIL: could not create exporter builder\n");
        return 1;
    }
    int failed =
        failed_call(ddog_trace_exporter_builder_enable_v1_protocol(builder), "enable V1 protocol") ||
        failed_call(ddog_trace_exporter_builder_enable_observations(builder), "enable observations");
    ddog_trace_exporter_builder_free(builder);
    return failed;
}

// Builds a V1 chunk, then sends it with a NULL exporter: nothing is encoded or sent, but the
// outputs must still be initialised.
static int verify_v1_construction_and_send(void) {
    ddog_TracerTraceChunksV1 *chunks = NULL;
    ddog_TracerSpanV1 *span = NULL;
    ddog_TracerSpanEventV1 *event = NULL;
    ddog_TraceExporterError *err = NULL;
    ddog_TraceExporterResponse *response = NULL;
    ddog_TraceExporterObservations observations;
    int failed = 1;

    ddog_TracerTraceChunkV1Fields chunk_fields = {
        .trace_id_low = 1,
        .trace_id_high = 0,
        .priority = 1,
        .has_priority = true,
        .origin = DDOG_CHARSLICE_C(""),
        .has_sampling_mechanism = false,
        .span_capacity = 1,
    };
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
    const uint8_t blob[] = {0x01, 0x02};
    const uint8_t key_a[] = "a";
    // Structured value {"a": 1}.
    ddog_TracerValueToken structured[] = {
        {.kind = DDOG_TRACER_VALUE_MAP, .child_count = 1},
        {.kind = DDOG_TRACER_VALUE_STRING, .bytes = {.ptr = key_a, .len = 1}},
        {.kind = DDOG_TRACER_VALUE_I64, .i64_value = 1},
    };

    if (failed_call(ddog_tracer_trace_chunks_v1_new(1, &chunks), "create V1 chunks") ||
        failed_call(ddog_tracer_trace_chunks_v1_begin_chunk(chunks, &chunk_fields),
                    "begin V1 chunk") ||
        failed_call(ddog_tracer_trace_chunks_v1_set_attr_string(chunks, DDOG_CHARSLICE_C("_dd.p.ts"),
                                                                DDOG_CHARSLICE_C("02")),
                    "set V1 chunk attribute") ||
        failed_call(ddog_tracer_span_v1_new(&span, &span_fields), "create V1 span") ||
        failed_call(ddog_tracer_span_v1_set_attr_string(span, DDOG_CHARSLICE_C("k"),
                                                        DDOG_CHARSLICE_C("v")),
                    "set V1 span string") ||
        failed_call(ddog_tracer_span_v1_set_attr_int(span, DDOG_CHARSLICE_C("i"), 7),
                    "set V1 span int") ||
        failed_call(ddog_tracer_span_v1_set_attr_double(span, DDOG_CHARSLICE_C("d"), 1.5),
                    "set V1 span double") ||
        failed_call(ddog_tracer_span_v1_set_attr_bool(span, DDOG_CHARSLICE_C("b"), true),
                    "set V1 span bool") ||
        failed_call(ddog_tracer_span_v1_set_attr_bytes(
                        span, DDOG_CHARSLICE_C("blob"),
                        (ddog_ByteSlice){.ptr = blob, .len = sizeof(blob)}),
                    "set V1 span bytes") ||
        failed_call(ddog_tracer_span_v1_set_attr_structured(
                        span, DDOG_CHARSLICE_C("_dd.stack"),
                        (ddog_Slice_TracerValueToken){
                            .ptr = structured,
                            .len = sizeof(structured) / sizeof(structured[0]),
                        }),
                    "set V1 span structured") ||
        failed_call(ddog_tracer_span_event_v1_new(&event, DDOG_CHARSLICE_C("exception"), 1),
                    "create V1 event") ||
        failed_call(ddog_tracer_span_event_v1_set_string(event, DDOG_CHARSLICE_C("exception.type"),
                                                         DDOG_CHARSLICE_C("RuntimeError")),
                    "set V1 event attribute")) {
        goto cleanup;
    }

    // add_event and push_span consume their argument on every return, error included.
    err = ddog_tracer_span_v1_add_event(span, event);
    event = NULL;
    if (failed_call(err, "add V1 event")) goto cleanup;
    err = ddog_tracer_trace_chunks_v1_push_span(chunks, span);
    span = NULL;
    if (failed_call(err, "push V1 span")) goto cleanup;

    memset(&observations, 0xff, sizeof(observations));
    // A NULL exporter is rejected; `chunks` is consumed either way.
    err = ddog_trace_exporter_send_trace_chunks_v1_observed(NULL, chunks, &response,
                                                            &observations, NULL);
    chunks = NULL;
    failed = err == NULL || response != NULL || observations.requests_count != 0 ||
        observations.bytes_sent != 0 || observations.status_code != 0;
    if (err != NULL) ddog_trace_exporter_error_free(err);
    if (response != NULL) ddog_trace_exporter_response_free(response);
    if (failed) fprintf(stderr, "FAIL: invalid observed V1 send did not initialise its outputs\n");

cleanup:
    ddog_tracer_span_event_v1_free(event);
    ddog_tracer_span_v1_free(span);
    ddog_tracer_trace_chunks_v1_free(chunks);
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
    if (verify_v1_builder() != 0) return 1;
    if (verify_v1_construction_and_send() != 0) return 1;

    printf("OK: libdatadog FFI smoke test passed\n");
    return 0;
}
