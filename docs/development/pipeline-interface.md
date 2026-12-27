# Pipeline interface development plan

A developer should be able to export a filter, give it an image, and use
detections from that same image in a host without linking the host to Qt,
GStreamer or DeepStream. Keep existing .conf, .gpsproj and ABI v1 exports usable.

## Delivery sequence

1. **Public names.** Discover unlinked always pads from the package catalog.
   Let gps-ship and the export dialog choose input and output names. Check
   unknown targets, invalid identifiers and duplicates before touching the
   destination. Keep GStreamer plugin pad names stable. Check the names in
   the manifest, generated guide and real Python host.
2. **Buffer identity.** Mark input buffers with a nonzero request identifier
   independent of PTS. Read it back only when the marker survives. Prove
   repeated PTS, dropped frames and a late answer cannot cause a false match.
3. **Object metadata.** Reuse the element SDK's ROI and optional DeepStream
   reader. Keep source, tracking ID, confidence, label and rectangle together.
   Exercise a deterministic detector without a GPU. Preserve unknown values.
4. **C boundary.** Expose a separate, discoverable versioned extension for
   tagged pushes and borrowed results. Keep module v1 and its callbacks intact.
   Test old hosts and old libraries, including a missing extension.
5. **Host SDKs.** Copy results before returning from native callbacks. Provide
   synchronous one-in/one-out processing with a bounded wait, plus streaming
   reads in Python and C++. Reject unsupported operations. Verify timeout,
   success, restart, invalid ports and object lifetime.
6. **Integration.** Package a real filter, compile a C++ host and run the
   bundled Python package. Exercise the Qt dialog offscreen, test SDK-only
   builds and run repository architecture, formatting and regression checks.

## Follow-up gates

- Persist aliases in documents after defining rename, template expansion,
  undo, paste, delete and share-link semantics. First release keeps aliases
  in the exported manifest and the reproducible export command.
- Before advertising batch correlation, verify per-source identity through
  mux, tracker and demux on DeepStream. Never assign a whole batch to a
  single request. For now use synchronous processing on one-to-one filters.
- Add typed tensor and mask outputs only after defining ownership, shape,
  strides and CPU/device memory. Measure copies and latency separately.
- Add asynchronous multi-request dispatch after defining limits, cancellation,
  drop reporting and one-to-many completion. Measure memory with slow readers.

## Release checklist

| Area | Verify | Failure condition |
| --- | --- | --- |
| Interface | Export the same filter from the dialog and CLI. Inspect the manifest, integration guide and plugin. | Host names leak into plugin pads, collide, or change the source document. |
| Metadata | Run the test detector on CPU. Run the traffic model on a DeepStream machine. Check class, rectangle, confidence, source and tracker where available. | The host must map GPU pixels to read detections or loses results after closing. |
| Correlation | Repeat presentation times, drop an input, let one call time out and restart. | An earlier result can satisfy a later request or an unmarked frame is treated as a match. |
| Compatibility | Load a v1-only library with both SDKs. Inspect the exported C symbols on a new library. | Legacy streaming fails or a missing extension silently enables matching. |
| Distribution | Build the standalone SDK. Compile the host from the exported folder and run its bundled Python package. | The host needs Studio headers or Qt. |

Use the repository build instructions in AGENTS.md. After the build, use
`ctest --test-dir build -j4 --output-on-failure -R 'frames_test|package_test|module_test|results_test|interface_test|cli_ship_test|runtime'`
for the short loop. Include Qt for the dialog. Run `deepstream.model` in
the DeepStream image with GPU access. The test counts detections above the
threshold across frames, not unique vehicles. Run the full test suite and
regenerate diagrams before merging.

## Adoption and rollback

1. Ship the updated export kit with Studio. Keep existing exported folders
   until the application has exercised a new export beside the previous one.
2. Upgrade the application SDK independently. Probe the results extension
   at startup. Continue using streaming on older packages or ask the operator
   to re-export when the application requires correlation.
3. Record the export command with the application configuration. Verify the
   expected port names and directions at startup. Test the exact filter with
   representative inputs before enabling matched requests.
4. If the deployed pipeline loses markers, keep the timeout visible. Revert
   to the earlier tested package or explicitly use uncorrelated streaming
   where it is acceptable. Never guess a match from timing.
