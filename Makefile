MAKE_DIR := make

include $(MAKE_DIR)/config.mk
include $(MAKE_DIR)/shared.mk
include $(MAKE_DIR)/target.mk
include $(MAKE_DIR)/flags.mk
include $(MAKE_DIR)/paths.mk
include $(MAKE_DIR)/sources.mk
include $(MAKE_DIR)/objects.mk
include $(MAKE_DIR)/rules-rigid-result.mk

ifeq ($(UNAME_S),Darwin)
OBJ += $(BUILD_DIR)/platform/ray_tracing_macos_file_panel.o
TEST_DEPS += $(BUILD_DIR)/platform/ray_tracing_macos_file_panel.o
endif

.PHONY: all clean run run-ide-theme run-daw-theme run-headless-smoke visual-harness visual-artifact package-desktop package-desktop-smoke package-desktop-self-test package-desktop-copy-desktop package-desktop-sync package-desktop-open package-desktop-remove package-desktop-refresh worker-version-contract package-linux-worker-contract package-linux-worker-dry-run package-linux-worker-clean package-linux-worker package-linux-worker-self-test package-linux-desktop-contract package-linux-desktop-clean package-linux-desktop-host-check package-linux-desktop package-linux-desktop-archive package-linux-desktop-self-test package-linux-desktop-determinism-test release-contract release-clean release-build release-bundle-audit release-sign release-verify release-verify-signed release-notarize release-staple release-verify-notarized release-artifact release-distribute release-desktop-refresh debug format video release relrun test test-stable test-legacy test-shared-theme-font-adapter test-ray-tracing-workspace-authoring-host test-ray-tracing-core-sim-runtime-frame-contract test-scene-editor-pane-host-contract test-water-surface-import-contract test-manifest-to-trace-export test-fluid-pack-contract-parity test-trio-scene-contract-diff native3d-render-audit ray-tracing-render-headless ray-tracing-job-runner ray-tracing-worker-runtime ray-tracing-material-preview-headless smooth-mesh-runtime-compile-tool test-ray-tracing-render-headless-preflight test-ray-tracing-render-headless-image-export test-ray-tracing-mirror-baseline-contract test-ray-tracing-render-headless-volume-handoff test-ray-tracing-render-headless-water-surface-handoff test-ray-tracing-render-headless-water-optics-review test-ray-tracing-render-headless-water-basin-surface-review test-ray-tracing-render-headless-water-moving-light-review test-ray-tracing-render-headless-water-long-motion-review test-ray-tracing-render-headless-water-object-coupling-review test-ray-tracing-render-headless-water-object-coupling-long-review test-ray-tracing-render-headless-tlas-blas-repeated-instance-stress test-smooth-mesh-reflection-fixtures test-smooth-mesh-reflection-matrix test-ray-tracing-tile-adaptive-t5-matrix test-ray-tracing-job-runner-smoke test-ray-tracing-job-runner-bundle-smoke test-ray-tracing-worker-version-contract test-ray-tracing-linux-worker-package-validator test-ray-tracing-release-contract-redaction test-ray-tracing-material-preview-headless test-ray-tracing-material-family-preview-grid test-ray-tracing-material-layer-control-preview-grid test-ray-tracing-material-stack-structure-proof-grid test-ray-tracing-spatial-caustic-phase4-matrix test-ray-tracing-spatial-caustic-phase6-surface-matrix test-ray-tracing-spatial-caustic-phase7-calibration-matrix test-ray-tracing-spatial-caustic-phase8-receiver-policy-matrix test-ray-tracing-spatial-caustic-phase9-transmitted-receiver-matrix test-ray-tracing-spatial-caustic-phase10-tangent-receiver-matrix test-ray-tracing-spatial-caustic-visual-sphere-mist-matrix test-ray-tracing-spatial-caustic-funnel-fixture-matrix test-ray-tracing-spatial-caustic-cylinder-lens-fixture test-ray-tracing-spatial-caustic-prism-lens-fixture test-ray-tracing-spatial-caustic-bowl-lens-fixture test-ray-tracing-spatial-caustic-mesh-dielectric-lens-fixture test-ray-tracing-ppm10-product-ab-fixture test-ray-tracing-spatial-caustic-authored-validation-matrix test-line-drawing-imported-mesh-runtime memory-check-build memory-check-run memory-check-audit clang-build fisics-build toolchain-contract dump-sema-runtime-scene-bridge
.PHONY: test-ray-tracing-folder-picker test-ray-tracing-path-opener test-menu-pane-host-contract test-scene-editor-mesh-pick-scroll-contract test-ray-tracing-vulkan-runtime-lifecycle-contract test-ray-tracing-vulkan-host-lifecycle-contract scene-project-render-request-tool test-optic-build-week-showcase test-ray-tracing-triangle-topology-stability test-starter-scene-profile-contract test-ray-tracing-evaluated-scene-preview-parity
.PHONY: test-scene-editor-foundation-a
.PHONY: capture-ray-tracing-mirror-recursive-fidelity-before-state test-ray-tracing-mirror-recursive-fidelity-contract test-ray-tracing-mirror-radiance-isolation
.PHONY: test-procedural-surface-graph-contract test-procedural-surface-feature-relief-visual-proof
.PHONY: test-procedural-surface-field-graph-contract test-procedural-surface-field-preset-visual-proof test-procedural-surface-binding-visual-proof test-procedural-surface-terrain-visual-proof test-procedural-surface-selected-face-visual-proof test-procedural-surface-shell-visual-proof test-procedural-surface-agent-iteration
.PHONY: test-procedural-surface-authoring-contract test-procedural-surface-authoring-document-adapter-contract test-procedural-surface-authoring-document-canvas-visual test-procedural-surface-authoring-contract-matrix test-procedural-surface-authoring-contract-matrix-material-microdetail test-procedural-surface-authoring-contract-matrix-material-microdetail-composed test-procedural-surface-authoring-contract-matrix-selector-material-microdetail test-procedural-surface-authoring-v2-curve-groom-contract test-procedural-surface-binding-contract test-procedural-surface-terrain-contract test-procedural-surface-selected-face-shell-contract test-procedural-surface-feature-relief-shell-contract test-procedural-surface-feature-relief-compiler-contract test-procedural-surface-shell-contract test-procedural-solid-visual-proof test-procedural-solid-psg12-visual-proof
.PHONY: test-procedural-solid-contract test-procedural-solid-authoring test-procedural-solid-psg11 test-procedural-solid-psg12 test-procedural-solid-agent-flow test-procedural-solid-psg11-flow test-procedural-solid-psg12-flow test-procedural-solid-psg17-visual-contract test-procedural-solid-psg17-visual-proof
.PHONY: procedural-surface-graph-tool procedural-surface-field-preset-asset-tool procedural-surface-agent-tool procedural-surface-shell-tool procedural-solid-asset-tool procedural-solid-agent-tool procedural-solid-authored-material-agent-tool procedural-solid-authored-binding-agent-tool test-procedural-solid-psg12
.PHONY: test-ray-tracing-artifact-comparison
.PHONY: release-local-artifact release-output-root-contract release-output-root-conformance
.PHONY: test-ray-tracing-compound-scene-handoff-import test-ray-tracing-compound-scene-handoff-import-sanitize test-ray-tracing-compound-scene-static-room-import test-ray-tracing-compound-scene-static-room-import-sanitize test-ray-tracing-compound-scene-room-geometry test-ray-tracing-compound-scene-room-geometry-sanitize
.PHONY: test-ray-tracing-compound-scene-evaluated-scene test-ray-tracing-compound-scene-evaluated-scene-sanitize test-ray-tracing-compound-scene-detached-geometry test-ray-tracing-compound-scene-detached-geometry-sanitize compound-scene-s9e-visual-proof-emitter test-ray-tracing-compound-scene-s9e-emitter test-ray-tracing-compound-scene-s9e-emitter-sanitize test-ray-tracing-compound-scene-s9e-visual-proof test-ray-tracing-compound-scene-assembly test-ray-tracing-compound-scene-assembly-sanitize test-ray-tracing-compound-scene-assembly-codec test-ray-tracing-compound-scene-assembly-codec-sanitize compound-scene-s9f-visual-proof-emitter test-ray-tracing-compound-scene-s9f-emitter test-ray-tracing-compound-scene-s9f-visual-proof compound-scene-s9h3-visual-proof-emitter test-ray-tracing-compound-scene-s9h3-emitter test-ray-tracing-compound-scene-s9h3-emitter-sanitize test-ray-tracing-compound-scene-s9h3-visual-proof test-ray-tracing-render-headless-compound-scene-ingestion test-ray-tracing-fresh-compound-collision-event-proof test-ray-tracing-compound-scene-z-up-comparison-proof test-ray-tracing-compound-scene-z-up-v2-import test-ray-tracing-compound-scene-z-up-v2-import-sanitize

include $(MAKE_DIR)/rules-build.mk
include $(MAKE_DIR)/rules-tools.mk
include $(MAKE_DIR)/rules-test.mk
include $(MAKE_DIR)/rules-atmosphere-optics.mk
include $(MAKE_DIR)/rules-motion-timing.mk
include $(MAKE_DIR)/rules-sequence-clock.mk
include $(MAKE_DIR)/rules-atmosphere.mk
include $(MAKE_DIR)/rules-memory-check.mk
include $(MAKE_DIR)/package-macos.mk
include $(MAKE_DIR)/package-macos-intel-worker.mk
include $(MAKE_DIR)/package-linux-worker.mk
include $(MAKE_DIR)/package-linux-desktop.mk
include $(MAKE_DIR)/release.mk

-include $(DEP)

include $(MAKE_DIR)/l4.mk
