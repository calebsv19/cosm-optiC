.PHONY: package-macos-intel-worker

package-macos-intel-worker:
	@test "$(UNAME_S)" = Darwin || (echo "The Intel macOS worker package requires a macOS assembly host"; exit 1)
	@test -n "$(INTEL_WORKER_RUNTIME_ROOT)" && test -n "$(INTEL_WORKER_PROVENANCE)" && test -n "$(INTEL_WORKER_PACKAGE_OUTPUT)" || \
		(echo "Set INTEL_WORKER_RUNTIME_ROOT, INTEL_WORKER_PROVENANCE, and INTEL_WORKER_PACKAGE_OUTPUT"; exit 1)
	@python3 -B tools/packaging/macos/assemble-worker-package.py \
		--worker-slug ray_tracing_intel_macos_worker \
		--runtime "$(INTEL_WORKER_RUNTIME_ROOT)" \
		--provenance "$(INTEL_WORKER_PROVENANCE)" \
		--output "$(INTEL_WORKER_PACKAGE_OUTPUT)"
