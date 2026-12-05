cmake_minimum_required(VERSION 3.20)

project(WinIOS
    VERSION 0.1.0
    DESCRIPTION "Windows ARM64 emulation research project"
    LANGUAGES CXX
)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

function(winios_set_warnings target)
    if(MSVC)
        target_compile_options(${target} PRIVATE /W4 /permissive- /FS)
    else()
        target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic)
    endif()
endfunction()

# Emulator core, shared by the demo executable and the unit tests.
add_library(winios_core STATIC
    src/cpu/cpu.cpp
    src/cpu/arm64_cpu_boot_state.cpp
    src/cpu/kernel_exception_vectors.cpp
    src/cpu/kernel_boot_timer_interrupt.cpp
    src/cpu/deterministic_virtual_timer.cpp
    src/cpu/early_scheduler_accounting.cpp
    src/cpu/sysreg.cpp
    src/cpu/darwin_sysreg_compat.cpp
    src/cpu/pointer_auth.cpp
    src/cpu/debug_architecture.cpp
    src/cpu/debug_exceptions.cpp
    src/cpu/gicv3.cpp
    src/cpu/mmu.cpp
    src/cpu/pmu.cpp
    src/cpu/psci.cpp
    src/cpu/smp_cluster.cpp
    src/cpu/smp_core_state.cpp
    src/cpu/smp_topology.cpp
    src/cpu/guest_memory_order.cpp
    src/device/virtual_device.cpp
    src/device/virtual_device_bus.cpp
    src/device/virtual_dma_engine.cpp
    src/device/virtual_dma_device.cpp
    src/device/virtual_iommu.cpp
    src/device/virtual_uart_device.cpp
    src/device/virtual_platform.cpp
    src/device/fdt_builder.cpp
    src/device/apple_devicetree.cpp
    src/device/kernel_boot_devicetree.cpp
    src/device/apple_devicetree_handoff.cpp
    src/device/mmio_diagnostics.cpp
    src/device/apple_aic.cpp
    src/device/apple_pmgr.cpp
    src/device/apple_display.cpp
    src/device/apple_ans2_storage.cpp
    src/device/apple_hardware_profile.cpp
    src/firmware/virtual_firmware.cpp
    src/firmware/apple_boot_config_manager.cpp
    src/firmware/kernel_boot_args_builder.cpp
    src/device/dma_payload_store.cpp
    src/device/recording_recovery.cpp
    src/reference/independent_reference_model.cpp
    src/cpu/smp_exclusive_monitor.cpp
    src/cpu/smp_shared_memory.cpp
    src/cpu/smp_interrupt_router.cpp
    src/cpu/smp_scheduler.cpp
    src/cpu/virtual_time.cpp
    src/debugger/debugger.cpp
    src/inferno/inferno_launcher.cpp
    src/loader/binary_loader.cpp
    src/loader/elf_loader.cpp
    src/loader/linux_boot_protocol.cpp
    src/loader/guest_memory_map.cpp
    src/loader/linux_image_loader.cpp
    src/loader/initramfs_loader.cpp
    src/loader/rootfs_builder.cpp
    src/loader/macho_loader.cpp
    src/loader/synthetic_kernel_loader.cpp
    src/loader/ramdisk_loader.cpp
    src/loader/apple_boot_artifact_inventory.cpp
    src/loader/apple_artifact_admission.cpp
    src/loader/apple_kernel_loader.cpp
    src/loader/apple_kernel_relocator.cpp
    src/loader/userspace_macho_loader.cpp
    src/loader/dyld_engine.cpp
    src/loader/real_artifact_harness.cpp
    src/loader/macho_corpus_builder.cpp
    src/loader/macho_fixture_corpus.cpp
    src/loader/kernel_image_parser.cpp
    src/loader/kernel_image_mapper.cpp
    src/loader/kernel_interval_map.cpp
    src/runtime/kernel_boot_coordinator.cpp
    src/runtime/early_kernel_services.cpp
    src/runtime/smp_kernel_boot_manager.cpp
    src/loader/independent_kernel_fixture.cpp
    src/loader/xnu_bootstrap_continuation.cpp
    src/loader/xnu_genuine_init_builder.cpp
    src/loader/xnu_instruction_provenance_tracker.cpp
    src/memory/xnu_page_allocator.cpp
    src/loader/macho_dependency_graph.cpp
    src/loader/macho_object_integrator.cpp
    src/loader/xnu_continuation_scheduler_runner.cpp
    src/loader/shared_library_mapper.cpp
    src/memory/memory.cpp
    src/memory/unified_memory.cpp
    src/memory/darwin_vm_object.cpp
    src/memory/memory_attributes.cpp
    src/memory/stage2_mmu.cpp
    src/memory/apple_physical_memory_map.cpp
    src/memory/kernel_memory_layout.cpp
    src/memory/boot_memory_descriptor.cpp
    src/memory/physical_page_manager.cpp
    src/memory/virtual_page_table.cpp
    src/memory/demand_paging_manager.cpp
    src/memory/kernel_heap_allocator.cpp
    src/memory/xnu_vm_map.cpp
    src/memory/xnu_zone_allocator.cpp
    src/memory/xnu_typed_allocator.cpp
    src/memory/canonical_physical_memory_map.cpp
    src/memory/independent_stack_exception_auditor.cpp
    src/memory/user_address_space.cpp
    src/memory/guest_memory_validator.cpp
    src/kernel/task.cpp
    src/kernel/thread.cpp
    src/kernel/bsd_process.cpp
    src/services/service_manager.cpp
    src/kernel/process_spawner.cpp
    src/kernel/arm_trap_frame.cpp
    src/kernel/user_stack.cpp
    src/kernel/user_syscall_dispatcher.cpp
    src/kernel/guest_trace_logger.cpp
    src/kernel/context_switch.cpp
    src/kernel/scheduler.cpp
    src/kernel/preemption_timer.cpp
    src/kernel/smp_scheduler.cpp
    src/kernel/sync.cpp
    src/kernel/syscall_dispatcher.cpp
    src/kernel/ipc.cpp
    src/kernel/pipe.cpp
    src/kernel/bootstrap_registry.cpp
    src/kernel/init_coordinator.cpp
    src/kernel/multi_process_scheduler.cpp
    src/loader/macho_user_loader.cpp
    src/loader/macho_dependency_graph.cpp
    src/loader/guest_dynamic_loader.cpp
    src/loader/app_inspector.cpp
    src/vfs/vfs.cpp
    src/crypto/sha256.cpp
    src/crypto/sha512.cpp
    src/crypto/ed25519.cpp
    src/storage/isolated_storage.cpp
    src/packaging/app_package.cpp
    src/packaging/app_registry.cpp
    src/packaging/package_installer.cpp
    src/packaging/canonical_path_validator.cpp
    src/security/capability_manager.cpp
    src/security/security_utils.cpp
    src/security/publisher_trust_store.cpp
    src/security/developer_keystore.cpp
    src/kernel/app_supervisor.cpp
    src/services/configuration_service.cpp
    src/services/diagnostics_service.cpp
    src/devices/device_registry.cpp
    src/devices/display_service.cpp
    src/devices/input_device_service.cpp
    src/devices/audio_service.cpp
    src/devices/sensor_service.cpp
    src/devices/network_service.cpp
    src/devices/clock_service.cpp
    src/devices/lifecycle_service.cpp
    src/devices/notification_service.cpp
    src/graphics/desktop_launcher.cpp
    src/runtime/system_clipboard.cpp
    src/apps/sample_apps.cpp
    src/runtime/userspace_coordinator.cpp
    src/kernel/handle_table.cpp
    src/kernel/driver_manager.cpp
    src/kernel/panic.cpp
    src/kernel/cpu_context.cpp
    src/kernel/exception_frame_manager.cpp
    src/runtime/guest_runtime.cpp
    src/runtime/guest_syscall_dispatcher.cpp
    src/runtime/elf_session.cpp
    src/runtime/session_manifest.cpp
    src/runtime/artifact_publication.cpp
    src/runtime/session_transaction.cpp
    src/runtime/transaction_recovery.cpp
    src/runtime/execution_checkpoint.cpp
    src/runtime/linux_boot_session.cpp
    src/runtime/linux_boot_milestones.cpp
    src/runtime/linux_syscall_abi.cpp
    src/runtime/userspace_runner.cpp
    src/runtime/linux_boot_snapshot.cpp
    src/runtime/darwin_boot_session.cpp
    src/runtime/darwin_syscall_dispatcher.cpp
    src/runtime/darwin_process_startup.cpp
    src/runtime/darwin_thread_runtime.cpp
    src/runtime/darwin_sync_primitives.cpp
    src/runtime/darwin_application_runner.cpp
    src/runtime/darwin_mach_ipc.cpp
    src/runtime/darwin_bsd_subsystem.cpp
    src/runtime/darwin_userspace_engine.cpp
    src/runtime/darwin_runtime_library.cpp
    src/runtime/launchd_daemon_manager.cpp
    src/runtime/execution_diagnostics.cpp
    src/runtime/springboard_app_supervisor.cpp
    src/runtime/darwin_platform_expert.cpp
    src/runtime/iokit_registry.cpp
    src/fs/apfs_parser.cpp
    src/runtime/darwin_boot_milestones.cpp
    src/runtime/apple_boot_dependency_graph.cpp
    src/runtime/apple_kernel_execution_engine.cpp
    src/runtime/apple_kernel_fault_analyzer.cpp
    src/runtime/apple_xnu_early_boot.cpp
    src/ui/display_window.cpp
    src/graphics/window_server.cpp
    src/graphics/virtual_display.cpp
    src/graphics/display_surface.cpp
    src/graphics/window_manager.cpp
    src/graphics/window_decorations.cpp
    src/graphics/multi_window_compositor.cpp
    src/graphics/desktop_controller.cpp
    src/documents/document_registry.cpp
    src/documents/document_stream_manager.cpp
    src/documents/file_picker_service.cpp
    src/documents/recent_document_manager.cpp
    src/documents/desktop_session_manager.cpp
    src/settings/settings_schema.cpp
    src/settings/system_state_manager.cpp
    src/settings/appearance_service.cpp
    src/settings/control_center_service.cpp
    src/settings/task_manager.cpp
    src/settings/accessibility_service.cpp
    src/graphics/window_animator.cpp
    src/graphics/compositor.cpp
    src/graphics/frame_scheduler.cpp
    src/graphics/display_snapshot.cpp
    src/graphics/frame_accounting.cpp
    src/renderer/software_renderer.cpp
    src/renderer/d3d11_renderer.cpp
    src/renderer/presentation_pacer.cpp
    src/input/virtual_input_device.cpp
    src/input/touch_event_queue.cpp
    src/input/host_input_queue.cpp
    src/input/coordinate_normalizer.cpp
    src/input/gesture_recognizer.cpp
    src/input/input_router.cpp
    src/runtime/guest_ui_runtime.cpp
    src/runtime/guest_event_services.cpp
    src/runtime/ui/theme.cpp
    src/runtime/ui/render_context.cpp
    src/runtime/ui/text_renderer.cpp
    src/runtime/ui/view.cpp
    src/runtime/ui/view_group.cpp
    src/runtime/ui/layout_engine.cpp
    src/runtime/ui/controls.cpp
    src/runtime/ui/event_loop.cpp
    src/runtime/ui/gesture_recognizer.cpp
    src/runtime/ui/event_dispatcher.cpp
    src/kernel/app_lifecycle_manager.cpp
    src/loader/app_package.cpp
    src/kernel/app_preferences.cpp
    src/runtime/ui/counter_app_view.cpp
    src/runtime/ui/notes_app_view.cpp
    src/app/elf_session_cli.cpp
    src/app/linux_boot_cli.cpp
    src/app/darwin_boot_cli.cpp
    src/trace/trace_ring_buffer.cpp
    src/trace/trace_serializer.cpp
    src/trace/trace_file_writer.cpp
    src/trace/trace_file_reader.cpp
    src/trace/trace_manager.cpp
    src/trace/trace_analyzer.cpp
    src/trace/trace_analysis_report.cpp
    src/snapshot/wsnap_format.cpp
    src/snapshot/snapshot_serializer.cpp
    src/snapshot/snapshot_validation.cpp
    src/snapshot/snapshot_restore.cpp
    src/snapshot/snapshot_manager.cpp
    src/snapshot/smp_snapshot_format.cpp
    src/snapshot/smp_snapshot_validation.cpp
    src/snapshot/smp_snapshot_manager.cpp
    src/sndl/sndl_format.cpp
    src/sndl/sndl_event_encoder.cpp
    src/sndl/sndl_writer.cpp
    src/sndl/sndl_recorder.cpp
    src/sndl/sndl_source_hooks.cpp
    src/sndl/sndl_validation.cpp
    src/sndl/sndl_v2_format.cpp
    src/sndl/sndl_v2_writer.cpp
    src/sndl/sndl_v2_recorder.cpp
    src/sndl/sndl_v2_validator.cpp
    src/replay/replay_checkpoint.cpp
    src/replay/replay_diagnostics.cpp
    src/replay/replay_divergence.cpp
    src/replay/replay_engine.cpp
    src/replay/replay_event_cursor.cpp
    src/replay/replay_input_router.cpp
    src/replay/replay_memory_report.cpp
    src/replay/replay_profiler.cpp
    src/replay/replay_report.cpp
    src/replay/replay_scheduler.cpp
    src/replay/replay_session.cpp
    src/replay/replay_state_hash.cpp
    src/replay/replay_workload.cpp
    src/replay/smp_replay_reader.cpp
    src/replay/smp_replay_cursor.cpp
    src/replay/smp_replay_coordinator.cpp
    src/runtime/guest_app_contract.cpp
    src/runtime/crt/mini_crt.cpp
    src/runtime/guest_allocator.cpp
    src/runtime/guest_runtime_lifecycle.cpp
    src/runtime/guest_storage_api.cpp
    src/runtime/guest_event_loop.cpp
    src/runtime/guest_async_io.cpp
    src/runtime/guest_ipc.cpp
    src/resources/resource_bundle.cpp
    src/resources/resource_manager.cpp
    src/runtime/ui/font_engine.cpp
    src/runtime/ui/guest_ui_framework.cpp
    src/runtime/ui/guest_layout_engine.cpp
    src/runtime/app_lifecycle.cpp
    src/runtime/app_preferences.cpp
    src/apps/campaign217_apps.cpp
    src/runtime/execution_boundary.cpp
)

target_include_directories(winios_core PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}/src"
    "${CMAKE_CURRENT_SOURCE_DIR}/include"
)

if(WIN32)
    # GetProcessMemoryInfo / PROCESS_MEMORY_COUNTERS_EX for Stage 21 memory probes.
    # bcrypt for cryptographic random generation (Campaign 231)
    # crypt32 for DPAPI key protection (Campaign 232)
    target_link_libraries(winios_core PUBLIC psapi bcrypt crypt32)
endif()

winios_set_warnings(winios_core)

add_executable(win_ios
    src/main.cpp
)

target_link_libraries(win_ios PRIVATE winios_core)
winios_set_warnings(win_ios)

include(CTest)

if(BUILD_TESTING)
    add_executable(memory_tests
        tests/unit/memory_tests.cpp
    )
    target_link_libraries(memory_tests PRIVATE winios_core)
    winios_set_warnings(memory_tests)
    add_test(NAME memory_tests COMMAND memory_tests)

    add_executable(cpu_tests
        tests/unit/cpu_tests.cpp
    )
    target_link_libraries(cpu_tests PRIVATE winios_core)
    winios_set_warnings(cpu_tests)
    add_test(NAME cpu_tests COMMAND cpu_tests)

    add_executable(debugger_tests
        tests/unit/debugger_tests.cpp
    )
    target_link_libraries(debugger_tests PRIVATE winios_core)
    winios_set_warnings(debugger_tests)
    add_test(NAME debugger_tests COMMAND debugger_tests)

    add_executable(loader_tests
        tests/unit/loader_tests.cpp
    )
    target_link_libraries(loader_tests PRIVATE winios_core)
    winios_set_warnings(loader_tests)
    add_test(NAME loader_tests COMMAND loader_tests)

    add_executable(runtime_tests
        tests/unit/runtime_tests.cpp
    )
    target_link_libraries(runtime_tests PRIVATE winios_core)
    winios_set_warnings(runtime_tests)
    add_test(NAME runtime_tests COMMAND runtime_tests)

    add_executable(stage47_elf_tests
        tests/unit/stage47_elf_tests.cpp
    )
    target_link_libraries(stage47_elf_tests PRIVATE winios_core)
    winios_set_warnings(stage47_elf_tests)
    add_test(NAME elf_loader_tests COMMAND stage47_elf_tests loader)
    add_test(NAME elf_execution_tests COMMAND stage47_elf_tests execution)

    add_executable(stage48_elf_hardening_tests tests/unit/stage48_elf_hardening_tests.cpp)
    target_link_libraries(stage48_elf_hardening_tests PRIVATE winios_core)
    winios_set_warnings(stage48_elf_hardening_tests)
    add_test(NAME elf_boundary_hardening_tests COMMAND stage48_elf_hardening_tests loader)
    add_test(NAME elf_runtime_hardening_tests COMMAND stage48_elf_hardening_tests runtime)
    set_tests_properties(elf_boundary_hardening_tests elf_runtime_hardening_tests
                         PROPERTIES TIMEOUT 30)

    add_executable(stage50_elf_session_tests tests/unit/stage50_elf_session_tests.cpp)
    target_link_libraries(stage50_elf_session_tests PRIVATE winios_core)
    winios_set_warnings(stage50_elf_session_tests)
    add_test(NAME elf_session_unit_tests COMMAND stage50_elf_session_tests unit)
    add_test(NAME elf_session_integration_tests COMMAND stage50_elf_session_tests integration)
    set_tests_properties(elf_session_unit_tests elf_session_integration_tests PROPERTIES TIMEOUT 60)

    add_executable(stage51_snapshot_continuation_tests tests/unit/stage51_snapshot_continuation_tests.cpp)
    target_link_libraries(stage51_snapshot_continuation_tests PRIVATE winios_core)
    winios_set_warnings(stage51_snapshot_continuation_tests)
    add_test(NAME elf_continuation_unit_tests COMMAND stage51_snapshot_continuation_tests unit)
    add_test(NAME elf_continuation_integration_tests COMMAND stage51_snapshot_continuation_tests integration)
    set_tests_properties(elf_continuation_unit_tests elf_continuation_integration_tests PROPERTIES TIMEOUT 60)

    add_executable(stage52_session_admission_tests tests/unit/stage52_session_admission_tests.cpp)
    target_link_libraries(stage52_session_admission_tests PRIVATE winios_core)
    winios_set_warnings(stage52_session_admission_tests)
    add_test(NAME elf_admission_unit_tests COMMAND stage52_session_admission_tests unit)
    add_test(NAME elf_admission_integration_tests COMMAND stage52_session_admission_tests integration)
    set_tests_properties(elf_admission_unit_tests elf_admission_integration_tests PROPERTIES TIMEOUT 60)

    add_executable(stage54_publication_tests tests/unit/stage54_publication_tests.cpp)
    target_link_libraries(stage54_publication_tests PRIVATE winios_core)
    winios_set_warnings(stage54_publication_tests)
    add_test(NAME elf_publication_unit_tests COMMAND stage54_publication_tests unit)
    add_test(NAME elf_publication_integration_tests COMMAND stage54_publication_tests integration)
    set_tests_properties(elf_publication_unit_tests elf_publication_integration_tests PROPERTIES TIMEOUT 120)

    add_executable(stage55_transaction_tests tests/unit/stage55_transaction_tests.cpp)
    target_link_libraries(stage55_transaction_tests PRIVATE winios_core)
    winios_set_warnings(stage55_transaction_tests)
    add_test(NAME elf_transaction_tests COMMAND stage55_transaction_tests)
    set_tests_properties(elf_transaction_tests PROPERTIES TIMEOUT 120)

    add_executable(stage56_recovery_tests tests/unit/stage56_recovery_tests.cpp)
    target_link_libraries(stage56_recovery_tests PRIVATE winios_core)
    winios_set_warnings(stage56_recovery_tests)
    add_test(NAME elf_recovery_tests COMMAND stage56_recovery_tests)
    set_tests_properties(elf_recovery_tests PROPERTIES TIMEOUT 120)

    add_executable(stage57_conformance_tests tests/unit/stage57_conformance_tests.cpp)
    target_link_libraries(stage57_conformance_tests PRIVATE winios_core)
    winios_set_warnings(stage57_conformance_tests)
    add_test(NAME elf_conformance_tests COMMAND stage57_conformance_tests)
    set_tests_properties(elf_conformance_tests PROPERTIES TIMEOUT 120)

    add_executable(stage58_integration_tests tests/unit/stage58_integration_tests.cpp)
    target_link_libraries(stage58_integration_tests PRIVATE winios_core)
    winios_set_warnings(stage58_integration_tests)
    add_test(NAME elf_integration_hardening_tests COMMAND stage58_integration_tests)
    set_tests_properties(elf_integration_hardening_tests PROPERTIES TIMEOUT 120)

    add_executable(stage59_audit_tests tests/unit/stage59_audit_tests.cpp)
    target_link_libraries(stage59_audit_tests PRIVATE winios_core)
    winios_set_warnings(stage59_audit_tests)
    add_test(NAME stage59_audit_tests COMMAND stage59_audit_tests)
    set_tests_properties(stage59_audit_tests PROPERTIES TIMEOUT 60)

    add_executable(stage60_mmu_tests tests/unit/stage60_mmu_tests.cpp)
    target_link_libraries(stage60_mmu_tests PRIVATE winios_core)
    winios_set_warnings(stage60_mmu_tests)
    add_test(NAME stage60_mmu_tests COMMAND stage60_mmu_tests)
    set_tests_properties(stage60_mmu_tests PROPERTIES TIMEOUT 60)

    add_executable(stage61_tlb_tests tests/unit/stage61_tlb_tests.cpp)
    target_link_libraries(stage61_tlb_tests PRIVATE winios_core)
    winios_set_warnings(stage61_tlb_tests)
    add_test(NAME stage61_tlb_tests COMMAND stage61_tlb_tests)
    set_tests_properties(stage61_tlb_tests PROPERTIES TIMEOUT 60)

    add_executable(stage62_exception_tests tests/unit/stage62_exception_tests.cpp)
    target_link_libraries(stage62_exception_tests PRIVATE winios_core)
    winios_set_warnings(stage62_exception_tests)
    add_test(NAME stage62_exception_tests COMMAND stage62_exception_tests)
    set_tests_properties(stage62_exception_tests PROPERTIES TIMEOUT 60)

    add_executable(stage63_interrupt_tests tests/unit/stage63_interrupt_tests.cpp)
    target_link_libraries(stage63_interrupt_tests PRIVATE winios_core)
    winios_set_warnings(stage63_interrupt_tests)
    add_test(NAME stage63_interrupt_tests COMMAND stage63_interrupt_tests)
    set_tests_properties(stage63_interrupt_tests PROPERTIES TIMEOUT 60)

    add_executable(stage64_fp_simd_tests tests/unit/stage64_fp_simd_tests.cpp)
    target_link_libraries(stage64_fp_simd_tests PRIVATE winios_core)
    winios_set_warnings(stage64_fp_simd_tests)
    add_test(NAME stage64_fp_simd_tests COMMAND stage64_fp_simd_tests)
    set_tests_properties(stage64_fp_simd_tests PROPERTIES TIMEOUT 60)

    add_executable(stage65_atomic_ordering_tests tests/unit/stage65_atomic_ordering_tests.cpp)
    target_link_libraries(stage65_atomic_ordering_tests PRIVATE winios_core)
    winios_set_warnings(stage65_atomic_ordering_tests)
    add_test(NAME stage65_atomic_ordering_tests COMMAND stage65_atomic_ordering_tests)
    set_tests_properties(stage65_atomic_ordering_tests PROPERTIES TIMEOUT 60)

    add_executable(stage66_virtual_device_tests tests/unit/stage66_virtual_device_tests.cpp)
    target_link_libraries(stage66_virtual_device_tests PRIVATE winios_core)
    winios_set_warnings(stage66_virtual_device_tests)
    add_test(NAME stage66_virtual_device_tests COMMAND stage66_virtual_device_tests)
    set_tests_properties(stage66_virtual_device_tests PROPERTIES TIMEOUT 60)

    add_executable(stage67_platform_topology_tests tests/unit/stage67_platform_topology_tests.cpp)
    target_link_libraries(stage67_platform_topology_tests PRIVATE winios_core)
    winios_set_warnings(stage67_platform_topology_tests)
    add_test(NAME stage67_platform_topology_tests COMMAND stage67_platform_topology_tests)
    set_tests_properties(stage67_platform_topology_tests PROPERTIES TIMEOUT 60)

    add_executable(stage68_smp_runtime_tests tests/unit/stage68_smp_runtime_tests.cpp)
    target_link_libraries(stage68_smp_runtime_tests PRIVATE winios_core)
    winios_set_warnings(stage68_smp_runtime_tests)
    add_test(NAME stage68_smp_runtime_tests COMMAND stage68_smp_runtime_tests)
    set_tests_properties(stage68_smp_runtime_tests PROPERTIES TIMEOUT 60)

    add_executable(stage69_guest_abi_tests tests/unit/stage69_guest_abi_tests.cpp)
    target_link_libraries(stage69_guest_abi_tests PRIVATE winios_core)
    winios_set_warnings(stage69_guest_abi_tests)
    add_test(NAME stage69_guest_abi_tests COMMAND stage69_guest_abi_tests)
    set_tests_properties(stage69_guest_abi_tests PROPERTIES TIMEOUT 60)

    add_executable(stage70_integrated_runtime_tests tests/unit/stage70_integrated_runtime_tests.cpp)
    target_link_libraries(stage70_integrated_runtime_tests PRIVATE winios_core)
    winios_set_warnings(stage70_integrated_runtime_tests)
    add_test(NAME stage70_integrated_runtime_tests COMMAND stage70_integrated_runtime_tests)
    set_tests_properties(stage70_integrated_runtime_tests PROPERTIES TIMEOUT 60)

    add_executable(stage71_performance_tests tests/unit/stage71_performance_tests.cpp)
    target_link_libraries(stage71_performance_tests PRIVATE winios_core)
    winios_set_warnings(stage71_performance_tests)
    add_test(NAME stage71_performance_tests COMMAND stage71_performance_tests)
    set_tests_properties(stage71_performance_tests PROPERTIES TIMEOUT 60)

    add_executable(stage72_release_readiness_tests tests/unit/stage72_release_readiness_tests.cpp)
    target_link_libraries(stage72_release_readiness_tests PRIVATE winios_core)
    winios_set_warnings(stage72_release_readiness_tests)
    add_test(NAME stage72_release_readiness_tests COMMAND stage72_release_readiness_tests)
    set_tests_properties(stage72_release_readiness_tests PROPERTIES TIMEOUT 60)

    add_executable(stage73_firmware_lifecycle_tests tests/unit/stage73_firmware_lifecycle_tests.cpp)
    target_link_libraries(stage73_firmware_lifecycle_tests PRIVATE winios_core)
    winios_set_warnings(stage73_firmware_lifecycle_tests)
    add_test(NAME stage73_firmware_lifecycle_tests COMMAND stage73_firmware_lifecycle_tests)
    set_tests_properties(stage73_firmware_lifecycle_tests PROPERTIES TIMEOUT 60)

    add_executable(stage74_boot_protocol_tests tests/unit/stage74_boot_protocol_tests.cpp)
    target_link_libraries(stage74_boot_protocol_tests PRIVATE winios_core)
    winios_set_warnings(stage74_boot_protocol_tests)
    add_test(NAME stage74_boot_protocol_tests COMMAND stage74_boot_protocol_tests)
    set_tests_properties(stage74_boot_protocol_tests PROPERTIES TIMEOUT 60)

    add_executable(stage75_fdt_tests tests/unit/stage75_fdt_tests.cpp)
    target_link_libraries(stage75_fdt_tests PRIVATE winios_core)
    winios_set_warnings(stage75_fdt_tests)
    add_test(NAME stage75_fdt_tests COMMAND stage75_fdt_tests)
    set_tests_properties(stage75_fdt_tests PROPERTIES TIMEOUT 60)

    add_executable(stage76_gic_timer_integration_tests tests/unit/stage76_gic_timer_integration_tests.cpp)
    target_link_libraries(stage76_gic_timer_integration_tests PRIVATE winios_core)
    winios_set_warnings(stage76_gic_timer_integration_tests)
    add_test(NAME stage76_gic_timer_integration_tests COMMAND stage76_gic_timer_integration_tests)
    set_tests_properties(stage76_gic_timer_integration_tests PROPERTIES TIMEOUT 60)

    add_executable(stage77_uart_earlycon_tests tests/unit/stage77_uart_earlycon_tests.cpp)
    target_link_libraries(stage77_uart_earlycon_tests PRIVATE winios_core)
    winios_set_warnings(stage77_uart_earlycon_tests)
    add_test(NAME stage77_uart_earlycon_tests COMMAND stage77_uart_earlycon_tests)
    set_tests_properties(stage77_uart_earlycon_tests PROPERTIES TIMEOUT 60)

    add_executable(stage78_memory_map_tests tests/unit/stage78_memory_map_tests.cpp)
    target_link_libraries(stage78_memory_map_tests PRIVATE winios_core)
    winios_set_warnings(stage78_memory_map_tests)
    add_test(NAME stage78_memory_map_tests COMMAND stage78_memory_map_tests)
    set_tests_properties(stage78_memory_map_tests PROPERTIES TIMEOUT 60)

    add_executable(stage79_image_loader_tests tests/unit/stage79_image_loader_tests.cpp)
    target_link_libraries(stage79_image_loader_tests PRIVATE winios_core)
    winios_set_warnings(stage79_image_loader_tests)
    add_test(NAME stage79_image_loader_tests COMMAND stage79_image_loader_tests)
    set_tests_properties(stage79_image_loader_tests PROPERTIES TIMEOUT 60)

    add_executable(stage80_initramfs_tests tests/unit/stage80_initramfs_tests.cpp)
    target_link_libraries(stage80_initramfs_tests PRIVATE winios_core)
    winios_set_warnings(stage80_initramfs_tests)
    add_test(NAME stage80_initramfs_tests COMMAND stage80_initramfs_tests)
    set_tests_properties(stage80_initramfs_tests PROPERTIES TIMEOUT 60)

    add_executable(stage81_boot_manager_tests tests/unit/stage81_boot_manager_tests.cpp)
    target_link_libraries(stage81_boot_manager_tests PRIVATE winios_core)
    winios_set_warnings(stage81_boot_manager_tests)
    add_test(NAME stage81_boot_manager_tests COMMAND stage81_boot_manager_tests)
    set_tests_properties(stage81_boot_manager_tests PROPERTIES TIMEOUT 60)

    add_executable(stage82_boot_milestone_tests tests/unit/stage82_boot_milestone_tests.cpp)
    target_link_libraries(stage82_boot_milestone_tests PRIVATE winios_core)
    winios_set_warnings(stage82_boot_milestone_tests)
    add_test(NAME stage82_boot_milestone_tests COMMAND stage82_boot_milestone_tests)
    set_tests_properties(stage82_boot_milestone_tests PROPERTIES TIMEOUT 60)

    add_executable(stage83_userspace_syscall_tests tests/unit/stage83_userspace_syscall_tests.cpp)
    target_link_libraries(stage83_userspace_syscall_tests PRIVATE winios_core)
    winios_set_warnings(stage83_userspace_syscall_tests)
    add_test(NAME stage83_userspace_syscall_tests COMMAND stage83_userspace_syscall_tests)
    set_tests_properties(stage83_userspace_syscall_tests PROPERTIES TIMEOUT 60)

    add_executable(stage84_rootfs_validation_tests tests/unit/stage84_rootfs_validation_tests.cpp)
    target_link_libraries(stage84_rootfs_validation_tests PRIVATE winios_core)
    winios_set_warnings(stage84_rootfs_validation_tests)
    add_test(NAME stage84_rootfs_validation_tests COMMAND stage84_rootfs_validation_tests)
    set_tests_properties(stage84_rootfs_validation_tests PROPERTIES TIMEOUT 60)

    add_executable(stage85_deterministic_boot_tests tests/unit/stage85_deterministic_boot_tests.cpp)
    target_link_libraries(stage85_deterministic_boot_tests PRIVATE winios_core)
    winios_set_warnings(stage85_deterministic_boot_tests)
    add_test(NAME stage85_deterministic_boot_tests COMMAND stage85_deterministic_boot_tests)
    set_tests_properties(stage85_deterministic_boot_tests PROPERTIES TIMEOUT 60)

    add_executable(stage86_readiness_audit_tests tests/unit/stage86_readiness_audit_tests.cpp)
    target_link_libraries(stage86_readiness_audit_tests PRIVATE winios_core)
    winios_set_warnings(stage86_readiness_audit_tests)
    add_test(NAME stage86_readiness_audit_tests COMMAND stage86_readiness_audit_tests)
    set_tests_properties(stage86_readiness_audit_tests PROPERTIES TIMEOUT 60)

    add_executable(macho_loader_tests tests/unit/macho_loader_tests.cpp)
    target_link_libraries(macho_loader_tests PRIVATE winios_core)
    winios_set_warnings(macho_loader_tests)
    add_test(NAME macho_loader_tests COMMAND macho_loader_tests)
    set_tests_properties(macho_loader_tests PROPERTIES TIMEOUT 60)

    add_executable(apple_devicetree_tests tests/unit/apple_devicetree_tests.cpp)
    target_link_libraries(apple_devicetree_tests PRIVATE winios_core)
    winios_set_warnings(apple_devicetree_tests)
    add_test(NAME apple_devicetree_tests COMMAND apple_devicetree_tests)
    set_tests_properties(apple_devicetree_tests PROPERTIES TIMEOUT 60)

    add_executable(apple_aic_tests tests/unit/apple_aic_tests.cpp)
    target_link_libraries(apple_aic_tests PRIVATE winios_core)
    winios_set_warnings(apple_aic_tests)
    add_test(NAME apple_aic_tests COMMAND apple_aic_tests)
    set_tests_properties(apple_aic_tests PROPERTIES TIMEOUT 60)

    add_executable(darwin_boot_session_tests tests/unit/darwin_boot_session_tests.cpp)
    target_link_libraries(darwin_boot_session_tests PRIVATE winios_core)
    winios_set_warnings(darwin_boot_session_tests)
    add_test(NAME darwin_boot_session_tests COMMAND darwin_boot_session_tests)
    set_tests_properties(darwin_boot_session_tests PROPERTIES TIMEOUT 60)

    add_executable(darwin_sysreg_and_trap_tests tests/unit/darwin_sysreg_and_trap_tests.cpp)
    target_link_libraries(darwin_sysreg_and_trap_tests PRIVATE winios_core)
    winios_set_warnings(darwin_sysreg_and_trap_tests)
    add_test(NAME darwin_sysreg_and_trap_tests COMMAND darwin_sysreg_and_trap_tests)
    set_tests_properties(darwin_sysreg_and_trap_tests PROPERTIES TIMEOUT 60)

    add_executable(display_window_tests tests/unit/display_window_tests.cpp)
    target_link_libraries(display_window_tests PRIVATE winios_core)
    winios_set_warnings(display_window_tests)
    add_test(NAME display_window_tests COMMAND display_window_tests)
    set_tests_properties(display_window_tests PROPERTIES TIMEOUT 60)

    add_executable(darwin_boot_cli_tests tests/unit/darwin_boot_cli_tests.cpp)
    target_link_libraries(darwin_boot_cli_tests PRIVATE winios_core)
    winios_set_warnings(darwin_boot_cli_tests)
    add_test(NAME darwin_boot_cli_tests COMMAND darwin_boot_cli_tests)
    set_tests_properties(darwin_boot_cli_tests PROPERTIES TIMEOUT 60)

    add_executable(xnu_mmu_kaslr_tests tests/unit/xnu_mmu_kaslr_tests.cpp)
    target_link_libraries(xnu_mmu_kaslr_tests PRIVATE winios_core)
    winios_set_warnings(xnu_mmu_kaslr_tests)
    add_test(NAME xnu_mmu_kaslr_tests COMMAND xnu_mmu_kaslr_tests)
    set_tests_properties(xnu_mmu_kaslr_tests PROPERTIES TIMEOUT 60)

    add_executable(darwin_platform_probing_tests tests/unit/darwin_platform_probing_tests.cpp)
    target_link_libraries(darwin_platform_probing_tests PRIVATE winios_core)
    winios_set_warnings(darwin_platform_probing_tests)
    add_test(NAME darwin_platform_probing_tests COMMAND darwin_platform_probing_tests)
    set_tests_properties(darwin_platform_probing_tests PROPERTIES TIMEOUT 60)

    add_executable(stage93_native_ios_readiness_audit_tests tests/unit/stage93_native_ios_readiness_audit_tests.cpp)
    target_link_libraries(stage93_native_ios_readiness_audit_tests PRIVATE winios_core)
    winios_set_warnings(stage93_native_ios_readiness_audit_tests)
    add_test(NAME stage93_native_ios_readiness_audit_tests COMMAND stage93_native_ios_readiness_audit_tests)
    set_tests_properties(stage93_native_ios_readiness_audit_tests PROPERTIES TIMEOUT 60)

    add_executable(stage94_hardware_profile_verification_tests tests/unit/stage94_hardware_profile_verification_tests.cpp)
    target_link_libraries(stage94_hardware_profile_verification_tests PRIVATE winios_core)
    winios_set_warnings(stage94_hardware_profile_verification_tests)
    add_test(NAME stage94_hardware_profile_verification_tests COMMAND stage94_hardware_profile_verification_tests)
    set_tests_properties(stage94_hardware_profile_verification_tests PROPERTIES TIMEOUT 60)

    add_executable(stage95_boot_artifact_inventory_tests tests/unit/stage95_boot_artifact_inventory_tests.cpp)
    target_link_libraries(stage95_boot_artifact_inventory_tests PRIVATE winios_core)
    winios_set_warnings(stage95_boot_artifact_inventory_tests)
    add_test(NAME stage95_boot_artifact_inventory_tests COMMAND stage95_boot_artifact_inventory_tests)
    set_tests_properties(stage95_boot_artifact_inventory_tests PROPERTIES TIMEOUT 60)

    add_executable(stage96_artifact_admission_tests tests/unit/stage96_artifact_admission_tests.cpp)
    target_link_libraries(stage96_artifact_admission_tests PRIVATE winios_core)
    winios_set_warnings(stage96_artifact_admission_tests)
    add_test(NAME stage96_artifact_admission_tests COMMAND stage96_artifact_admission_tests)
    set_tests_properties(stage96_artifact_admission_tests PROPERTIES TIMEOUT 60)

    add_executable(stage97_boot_config_manager_tests tests/unit/stage97_boot_config_manager_tests.cpp)
    target_link_libraries(stage97_boot_config_manager_tests PRIVATE winios_core)
    winios_set_warnings(stage97_boot_config_manager_tests)
    add_test(NAME stage97_boot_config_manager_tests COMMAND stage97_boot_config_manager_tests)
    set_tests_properties(stage97_boot_config_manager_tests PROPERTIES TIMEOUT 60)

    add_executable(stage98_boot_dependency_graph_tests tests/unit/stage98_boot_dependency_graph_tests.cpp)
    target_link_libraries(stage98_boot_dependency_graph_tests PRIVATE winios_core)
    winios_set_warnings(stage98_boot_dependency_graph_tests)
    add_test(NAME stage98_boot_dependency_graph_tests COMMAND stage98_boot_dependency_graph_tests)
    set_tests_properties(stage98_boot_dependency_graph_tests PROPERTIES TIMEOUT 60)

    add_executable(stage99_physical_memory_map_tests tests/unit/stage99_physical_memory_map_tests.cpp)
    target_link_libraries(stage99_physical_memory_map_tests PRIVATE winios_core)
    winios_set_warnings(stage99_physical_memory_map_tests)
    add_test(NAME stage99_physical_memory_map_tests COMMAND stage99_physical_memory_map_tests)
    set_tests_properties(stage99_physical_memory_map_tests PROPERTIES TIMEOUT 60)

    add_executable(stage100_kernel_loader_tests tests/unit/stage100_kernel_loader_tests.cpp)
    target_link_libraries(stage100_kernel_loader_tests PRIVATE winios_core)
    winios_set_warnings(stage100_kernel_loader_tests)
    add_test(NAME stage100_kernel_loader_tests COMMAND stage100_kernel_loader_tests)
    set_tests_properties(stage100_kernel_loader_tests PROPERTIES TIMEOUT 60)

    add_executable(stage101_kernel_relocation_tests tests/unit/stage101_kernel_relocation_tests.cpp)
    target_link_libraries(stage101_kernel_relocation_tests PRIVATE winios_core)
    winios_set_warnings(stage101_kernel_relocation_tests)
    add_test(NAME stage101_kernel_relocation_tests COMMAND stage101_kernel_relocation_tests)
    set_tests_properties(stage101_kernel_relocation_tests PROPERTIES TIMEOUT 60)

    add_executable(stage102_kernel_entry_execution_tests tests/unit/stage102_kernel_entry_execution_tests.cpp)
    target_link_libraries(stage102_kernel_entry_execution_tests PRIVATE winios_core)
    winios_set_warnings(stage102_kernel_entry_execution_tests)
    add_test(NAME stage102_kernel_entry_execution_tests COMMAND stage102_kernel_entry_execution_tests)
    set_tests_properties(stage102_kernel_entry_execution_tests PROPERTIES TIMEOUT 60)

    add_executable(stage103_kernel_fault_analysis_tests tests/unit/stage103_kernel_fault_analysis_tests.cpp)
    target_link_libraries(stage103_kernel_fault_analysis_tests PRIVATE winios_core)
    winios_set_warnings(stage103_kernel_fault_analysis_tests)
    add_test(NAME stage103_kernel_fault_analysis_tests COMMAND stage103_kernel_fault_analysis_tests)
    set_tests_properties(stage103_kernel_fault_analysis_tests PROPERTIES TIMEOUT 60)

    add_executable(stage104_boot_args_abi_tests tests/unit/stage104_boot_args_abi_tests.cpp)
    target_link_libraries(stage104_boot_args_abi_tests PRIVATE winios_core)
    winios_set_warnings(stage104_boot_args_abi_tests)
    add_test(NAME stage104_boot_args_abi_tests COMMAND stage104_boot_args_abi_tests)
    set_tests_properties(stage104_boot_args_abi_tests PROPERTIES TIMEOUT 60)

    add_executable(stage105_devicetree_handoff_tests tests/unit/stage105_devicetree_handoff_tests.cpp)
    target_link_libraries(stage105_devicetree_handoff_tests PRIVATE winios_core)
    winios_set_warnings(stage105_devicetree_handoff_tests)
    add_test(NAME stage105_devicetree_handoff_tests COMMAND stage105_devicetree_handoff_tests)
    set_tests_properties(stage105_devicetree_handoff_tests PROPERTIES TIMEOUT 60)

    add_executable(stage106_xnu_early_boot_tests tests/unit/stage106_xnu_early_boot_tests.cpp)
    target_link_libraries(stage106_xnu_early_boot_tests PRIVATE winios_core)
    winios_set_warnings(stage106_xnu_early_boot_tests)
    add_test(NAME stage106_xnu_early_boot_tests COMMAND stage106_xnu_early_boot_tests)
    set_tests_properties(stage106_xnu_early_boot_tests PROPERTIES TIMEOUT 60)

    add_executable(stage107_mmu_translation_tests tests/unit/stage107_mmu_translation_tests.cpp)
    target_link_libraries(stage107_mmu_translation_tests PRIVATE winios_core)
    winios_set_warnings(stage107_mmu_translation_tests)
    add_test(NAME stage107_mmu_translation_tests COMMAND stage107_mmu_translation_tests)
    set_tests_properties(stage107_mmu_translation_tests PROPERTIES TIMEOUT 60)

    add_executable(stage108_exception_sysreg_tests tests/unit/stage108_exception_sysreg_tests.cpp)
    target_link_libraries(stage108_exception_sysreg_tests PRIVATE winios_core)
    winios_set_warnings(stage108_exception_sysreg_tests)
    add_test(NAME stage108_exception_sysreg_tests COMMAND stage108_exception_sysreg_tests)
    set_tests_properties(stage108_exception_sysreg_tests PROPERTIES TIMEOUT 60)

    add_executable(stage109_aic2_interrupt_tests tests/unit/stage109_aic2_interrupt_tests.cpp)
    target_link_libraries(stage109_aic2_interrupt_tests PRIVATE winios_core)
    winios_set_warnings(stage109_aic2_interrupt_tests)
    add_test(NAME stage109_aic2_interrupt_tests COMMAND stage109_aic2_interrupt_tests)
    set_tests_properties(stage109_aic2_interrupt_tests PROPERTIES TIMEOUT 60)

    add_executable(stage110_timer_clock_tests tests/unit/stage110_timer_clock_tests.cpp)
    target_link_libraries(stage110_timer_clock_tests PRIVATE winios_core)
    winios_set_warnings(stage110_timer_clock_tests)
    add_test(NAME stage110_timer_clock_tests COMMAND stage110_timer_clock_tests)
    set_tests_properties(stage110_timer_clock_tests PROPERTIES TIMEOUT 60)

    add_executable(stage111_smp_boot_tests tests/unit/stage111_smp_boot_tests.cpp)
    target_link_libraries(stage111_smp_boot_tests PRIVATE winios_core)
    winios_set_warnings(stage111_smp_boot_tests)
    add_test(NAME stage111_smp_boot_tests COMMAND stage111_smp_boot_tests)
    set_tests_properties(stage111_smp_boot_tests PROPERTIES TIMEOUT 60)

    add_executable(stage112_kernel_entry_tests tests/unit/stage112_kernel_entry_tests.cpp)
    target_link_libraries(stage112_kernel_entry_tests PRIVATE winios_core)
    winios_set_warnings(stage112_kernel_entry_tests)
    add_test(NAME stage112_kernel_entry_tests COMMAND stage112_kernel_entry_tests)
    set_tests_properties(stage112_kernel_entry_tests PROPERTIES TIMEOUT 60)

    add_executable(stage113_iokit_foundation_tests tests/unit/stage113_iokit_foundation_tests.cpp)
    target_link_libraries(stage113_iokit_foundation_tests PRIVATE winios_core)
    winios_set_warnings(stage113_iokit_foundation_tests)
    add_test(NAME stage113_iokit_foundation_tests COMMAND stage113_iokit_foundation_tests)
    set_tests_properties(stage113_iokit_foundation_tests PROPERTIES TIMEOUT 60)

    add_executable(stage114_platform_expert_pmgr_tests tests/unit/stage114_platform_expert_pmgr_tests.cpp)
    target_link_libraries(stage114_platform_expert_pmgr_tests PRIVATE winios_core)
    winios_set_warnings(stage114_platform_expert_pmgr_tests)
    add_test(NAME stage114_platform_expert_pmgr_tests COMMAND stage114_platform_expert_pmgr_tests)
    set_tests_properties(stage114_platform_expert_pmgr_tests PROPERTIES TIMEOUT 60)

    add_executable(stage115_peripheral_readiness_tests tests/unit/stage115_peripheral_readiness_tests.cpp)
    target_link_libraries(stage115_peripheral_readiness_tests PRIVATE winios_core)
    winios_set_warnings(stage115_peripheral_readiness_tests)
    add_test(NAME stage115_peripheral_readiness_tests COMMAND stage115_peripheral_readiness_tests)
    set_tests_properties(stage115_peripheral_readiness_tests PROPERTIES TIMEOUT 60)

    add_executable(stage116_apfs_parser_tests tests/unit/stage116_apfs_parser_tests.cpp)
    target_link_libraries(stage116_apfs_parser_tests PRIVATE winios_core)
    winios_set_warnings(stage116_apfs_parser_tests)
    add_test(NAME stage116_apfs_parser_tests COMMAND stage116_apfs_parser_tests)
    set_tests_properties(stage116_apfs_parser_tests PROPERTIES TIMEOUT 60)

    add_executable(stage117_rootfs_discovery_tests tests/unit/stage117_rootfs_discovery_tests.cpp)
    target_link_libraries(stage117_rootfs_discovery_tests PRIVATE winios_core)
    winios_set_warnings(stage117_rootfs_discovery_tests)
    add_test(NAME stage117_rootfs_discovery_tests COMMAND stage117_rootfs_discovery_tests)
    set_tests_properties(stage117_rootfs_discovery_tests PROPERTIES TIMEOUT 60)

    add_executable(stage118_ramdisk_volume_tests tests/unit/stage118_ramdisk_volume_tests.cpp)
    target_link_libraries(stage118_ramdisk_volume_tests PRIVATE winios_core)
    winios_set_warnings(stage118_ramdisk_volume_tests)
    add_test(NAME stage118_ramdisk_volume_tests COMMAND stage118_ramdisk_volume_tests)
    set_tests_properties(stage118_ramdisk_volume_tests PROPERTIES TIMEOUT 60)

    add_executable(stage119_storage_io_tests tests/unit/stage119_storage_io_tests.cpp)
    target_link_libraries(stage119_storage_io_tests PRIVATE winios_core)
    winios_set_warnings(stage119_storage_io_tests)
    add_test(NAME stage119_storage_io_tests COMMAND stage119_storage_io_tests)
    set_tests_properties(stage119_storage_io_tests PROPERTIES TIMEOUT 60)

    add_executable(stage120_root_boot_handoff_tests tests/unit/stage120_root_boot_handoff_tests.cpp)
    target_link_libraries(stage120_root_boot_handoff_tests PRIVATE winios_core)
    winios_set_warnings(stage120_root_boot_handoff_tests)
    add_test(NAME stage120_root_boot_handoff_tests COMMAND stage120_root_boot_handoff_tests)
    set_tests_properties(stage120_root_boot_handoff_tests PROPERTIES TIMEOUT 60)

    add_executable(stage121_userspace_macho_tests tests/unit/stage121_userspace_macho_tests.cpp)
    target_link_libraries(stage121_userspace_macho_tests PRIVATE winios_core)
    winios_set_warnings(stage121_userspace_macho_tests)
    add_test(NAME stage121_userspace_macho_tests COMMAND stage121_userspace_macho_tests)
    set_tests_properties(stage121_userspace_macho_tests PROPERTIES TIMEOUT 60)

    add_executable(stage122_arm64e_pac_tests tests/unit/stage122_arm64e_pac_tests.cpp)
    target_link_libraries(stage122_arm64e_pac_tests PRIVATE winios_core)
    winios_set_warnings(stage122_arm64e_pac_tests)
    add_test(NAME stage122_arm64e_pac_tests COMMAND stage122_arm64e_pac_tests)
    set_tests_properties(stage122_arm64e_pac_tests PROPERTIES TIMEOUT 60)

    add_executable(stage123_dyld_dynamic_linking_tests tests/unit/stage123_dyld_dynamic_linking_tests.cpp)
    target_link_libraries(stage123_dyld_dynamic_linking_tests PRIVATE winios_core)
    winios_set_warnings(stage123_dyld_dynamic_linking_tests)
    add_test(NAME stage123_dyld_dynamic_linking_tests COMMAND stage123_dyld_dynamic_linking_tests)
    set_tests_properties(stage123_dyld_dynamic_linking_tests PROPERTIES TIMEOUT 60)

    add_executable(stage124_mach_syscall_ipc_tests tests/unit/stage124_mach_syscall_ipc_tests.cpp)
    target_link_libraries(stage124_mach_syscall_ipc_tests PRIVATE winios_core)
    winios_set_warnings(stage124_mach_syscall_ipc_tests)
    add_test(NAME stage124_mach_syscall_ipc_tests COMMAND stage124_mach_syscall_ipc_tests)
    set_tests_properties(stage124_mach_syscall_ipc_tests PROPERTIES TIMEOUT 60)

    add_executable(stage125_bsd_posix_subsystem_tests tests/unit/stage125_bsd_posix_subsystem_tests.cpp)
    target_link_libraries(stage125_bsd_posix_subsystem_tests PRIVATE winios_core)
    winios_set_warnings(stage125_bsd_posix_subsystem_tests)
    add_test(NAME stage125_bsd_posix_subsystem_tests COMMAND stage125_bsd_posix_subsystem_tests)
    set_tests_properties(stage125_bsd_posix_subsystem_tests PROPERTIES TIMEOUT 60)

    add_executable(stage126_launchd_daemon_tests tests/unit/stage126_launchd_daemon_tests.cpp)
    target_link_libraries(stage126_launchd_daemon_tests PRIVATE winios_core)
    winios_set_warnings(stage126_launchd_daemon_tests)
    add_test(NAME stage126_launchd_daemon_tests COMMAND stage126_launchd_daemon_tests)
    set_tests_properties(stage126_launchd_daemon_tests PROPERTIES TIMEOUT 60)

    add_executable(stage127_windowserver_graphics_tests tests/unit/stage127_windowserver_graphics_tests.cpp)
    target_link_libraries(stage127_windowserver_graphics_tests PRIVATE winios_core)
    winios_set_warnings(stage127_windowserver_graphics_tests)
    add_test(NAME stage127_windowserver_graphics_tests COMMAND stage127_windowserver_graphics_tests)
    set_tests_properties(stage127_windowserver_graphics_tests PROPERTIES TIMEOUT 60)

    add_executable(stage128_springboard_native_app_tests tests/unit/stage128_springboard_native_app_tests.cpp)
    target_link_libraries(stage128_springboard_native_app_tests PRIVATE winios_core)
    winios_set_warnings(stage128_springboard_native_app_tests)
    add_test(NAME stage128_springboard_native_app_tests COMMAND stage128_springboard_native_app_tests)
    set_tests_properties(stage128_springboard_native_app_tests PROPERTIES TIMEOUT 60)

    add_executable(stage130_end_to_end_pipeline_tests tests/unit/stage130_end_to_end_pipeline_tests.cpp)
    target_link_libraries(stage130_end_to_end_pipeline_tests PRIVATE winios_core)
    winios_set_warnings(stage130_end_to_end_pipeline_tests)
    add_test(NAME stage130_end_to_end_pipeline_tests COMMAND stage130_end_to_end_pipeline_tests)
    set_tests_properties(stage130_end_to_end_pipeline_tests PROPERTIES TIMEOUT 60)

    add_executable(stage131_artifact_admission_tests tests/unit/stage131_artifact_admission_tests.cpp)
    target_link_libraries(stage131_artifact_admission_tests PRIVATE winios_core)
    winios_set_warnings(stage131_artifact_admission_tests)
    add_test(NAME stage131_artifact_admission_tests COMMAND stage131_artifact_admission_tests)
    set_tests_properties(stage131_artifact_admission_tests PROPERTIES TIMEOUT 60)

    add_executable(stage132_macho_execution_tests tests/unit/stage132_macho_execution_tests.cpp)
    target_link_libraries(stage132_macho_execution_tests PRIVATE winios_core)
    winios_set_warnings(stage132_macho_execution_tests)
    add_test(NAME stage132_macho_execution_tests COMMAND stage132_macho_execution_tests)
    set_tests_properties(stage132_macho_execution_tests PROPERTIES TIMEOUT 60)

    add_executable(stage133_dyld_integration_tests tests/unit/stage133_dyld_integration_tests.cpp)
    target_link_libraries(stage133_dyld_integration_tests PRIVATE winios_core)
    winios_set_warnings(stage133_dyld_integration_tests)
    add_test(NAME stage133_dyld_integration_tests COMMAND stage133_dyld_integration_tests)
    set_tests_properties(stage133_dyld_integration_tests PROPERTIES TIMEOUT 60)

    add_executable(stage134_mach_bsd_integration_tests tests/unit/stage134_mach_bsd_integration_tests.cpp)
    target_link_libraries(stage134_mach_bsd_integration_tests PRIVATE winios_core)
    winios_set_warnings(stage134_mach_bsd_integration_tests)
    add_test(NAME stage134_mach_bsd_integration_tests COMMAND stage134_mach_bsd_integration_tests)
    set_tests_properties(stage134_mach_bsd_integration_tests PROPERTIES TIMEOUT 60)

    add_executable(stage135_launchd_execution_gate_tests tests/unit/stage135_launchd_execution_gate_tests.cpp)
    target_link_libraries(stage135_launchd_execution_gate_tests PRIVATE winios_core)
    winios_set_warnings(stage135_launchd_execution_gate_tests)
    add_test(NAME stage135_launchd_execution_gate_tests COMMAND stage135_launchd_execution_gate_tests)
    set_tests_properties(stage135_launchd_execution_gate_tests PROPERTIES TIMEOUT 60)

    add_executable(stage136_darwin_service_startup_tests tests/unit/stage136_darwin_service_startup_tests.cpp)
    target_link_libraries(stage136_darwin_service_startup_tests PRIVATE winios_core)
    winios_set_warnings(stage136_darwin_service_startup_tests)
    add_test(NAME stage136_darwin_service_startup_tests COMMAND stage136_darwin_service_startup_tests)
    set_tests_properties(stage136_darwin_service_startup_tests PROPERTIES TIMEOUT 60)

    add_executable(stage137_graphics_execution_tests tests/unit/stage137_graphics_execution_tests.cpp)
    target_link_libraries(stage137_graphics_execution_tests PRIVATE winios_core)
    winios_set_warnings(stage137_graphics_execution_tests)
    add_test(NAME stage137_graphics_execution_tests COMMAND stage137_graphics_execution_tests)
    set_tests_properties(stage137_graphics_execution_tests PROPERTIES TIMEOUT 60)

    add_executable(stage138_springboard_execution_tests tests/unit/stage138_springboard_execution_tests.cpp)
    target_link_libraries(stage138_springboard_execution_tests PRIVATE winios_core)
    winios_set_warnings(stage138_springboard_execution_tests)
    add_test(NAME stage138_springboard_execution_tests COMMAND stage138_springboard_execution_tests)
    set_tests_properties(stage138_springboard_execution_tests PROPERTIES TIMEOUT 60)

    add_executable(stage139_native_app_execution_tests tests/unit/stage139_native_app_execution_tests.cpp)
    target_link_libraries(stage139_native_app_execution_tests PRIVATE winios_core)
    winios_set_warnings(stage139_native_app_execution_tests)
    add_test(NAME stage139_native_app_execution_tests COMMAND stage139_native_app_execution_tests)
    set_tests_properties(stage139_native_app_execution_tests PROPERTIES TIMEOUT 60)

    add_executable(stage142_el0_conformance_tests tests/unit/stage142_el0_conformance_tests.cpp)
    target_link_libraries(stage142_el0_conformance_tests PRIVATE winios_core)
    winios_set_warnings(stage142_el0_conformance_tests)
    add_test(NAME stage142_el0_conformance_tests COMMAND stage142_el0_conformance_tests)
    set_tests_properties(stage142_el0_conformance_tests PROPERTIES TIMEOUT 60)

    add_executable(stage143_svc_exception_tests tests/unit/stage143_svc_exception_tests.cpp)
    target_link_libraries(stage143_svc_exception_tests PRIVATE winios_core)
    winios_set_warnings(stage143_svc_exception_tests)
    add_test(NAME stage143_svc_exception_tests COMMAND stage143_svc_exception_tests)
    set_tests_properties(stage143_svc_exception_tests PROPERTIES TIMEOUT 60)

    add_executable(stage144_bsd_syscall_abi_tests tests/unit/stage144_bsd_syscall_abi_tests.cpp)
    target_link_libraries(stage144_bsd_syscall_abi_tests PRIVATE winios_core)
    winios_set_warnings(stage144_bsd_syscall_abi_tests)
    add_test(NAME stage144_bsd_syscall_abi_tests COMMAND stage144_bsd_syscall_abi_tests)
    set_tests_properties(stage144_bsd_syscall_abi_tests PROPERTIES TIMEOUT 60)

    add_executable(stage145_mach_ipc_abi_tests tests/unit/stage145_mach_ipc_abi_tests.cpp)
    target_link_libraries(stage145_mach_ipc_abi_tests PRIVATE winios_core)
    winios_set_warnings(stage145_mach_ipc_abi_tests)
    add_test(NAME stage145_mach_ipc_abi_tests COMMAND stage145_mach_ipc_abi_tests)
    set_tests_properties(stage145_mach_ipc_abi_tests PROPERTIES TIMEOUT 60)

    add_executable(stage146_userspace_memory_tests tests/unit/stage146_userspace_memory_tests.cpp)
    target_link_libraries(stage146_userspace_memory_tests PRIVATE winios_core)
    winios_set_warnings(stage146_userspace_memory_tests)
    add_test(NAME stage146_userspace_memory_tests COMMAND stage146_userspace_memory_tests)
    set_tests_properties(stage146_userspace_memory_tests PROPERTIES TIMEOUT 60)

    add_executable(stage147_macho_admission_tests tests/unit/stage147_macho_admission_tests.cpp)
    target_link_libraries(stage147_macho_admission_tests PRIVATE winios_core)
    winios_set_warnings(stage147_macho_admission_tests)
    add_test(NAME stage147_macho_admission_tests COMMAND stage147_macho_admission_tests)
    set_tests_properties(stage147_macho_admission_tests PROPERTIES TIMEOUT 60)

    add_executable(stage148_dyld_compatibility_tests tests/unit/stage148_dyld_compatibility_tests.cpp)
    target_link_libraries(stage148_dyld_compatibility_tests PRIVATE winios_core)
    winios_set_warnings(stage148_dyld_compatibility_tests)
    add_test(NAME stage148_dyld_compatibility_tests COMMAND stage148_dyld_compatibility_tests)
    set_tests_properties(stage148_dyld_compatibility_tests PROPERTIES TIMEOUT 60)

    add_executable(stage149_pac_conformance_tests tests/unit/stage149_pac_conformance_tests.cpp)
    target_link_libraries(stage149_pac_conformance_tests PRIVATE winios_core)
    winios_set_warnings(stage149_pac_conformance_tests)
    add_test(NAME stage149_pac_conformance_tests COMMAND stage149_pac_conformance_tests)
    set_tests_properties(stage149_pac_conformance_tests PROPERTIES TIMEOUT 60)

    add_executable(stage150_process_thread_tests tests/unit/stage150_process_thread_tests.cpp)
    target_link_libraries(stage150_process_thread_tests PRIVATE winios_core)
    winios_set_warnings(stage150_process_thread_tests)
    add_test(NAME stage150_process_thread_tests COMMAND stage150_process_thread_tests)
    set_tests_properties(stage150_process_thread_tests PROPERTIES TIMEOUT 60)

    add_executable(stage151_vfs_integration_tests tests/unit/stage151_vfs_integration_tests.cpp)
    target_link_libraries(stage151_vfs_integration_tests PRIVATE winios_core)
    winios_set_warnings(stage151_vfs_integration_tests)
    add_test(NAME stage151_vfs_integration_tests COMMAND stage151_vfs_integration_tests)
    set_tests_properties(stage151_vfs_integration_tests PROPERTIES TIMEOUT 60)

    add_executable(stage152_service_lifecycle_tests tests/unit/stage152_service_lifecycle_tests.cpp)
    target_link_libraries(stage152_service_lifecycle_tests PRIVATE winios_core)
    winios_set_warnings(stage152_service_lifecycle_tests)
    add_test(NAME stage152_service_lifecycle_tests COMMAND stage152_service_lifecycle_tests)
    set_tests_properties(stage152_service_lifecycle_tests PROPERTIES TIMEOUT 60)

    add_executable(stage153_genuine_artifact_readiness_tests tests/unit/stage153_genuine_artifact_readiness_tests.cpp)
    target_link_libraries(stage153_genuine_artifact_readiness_tests PRIVATE winios_core)
    winios_set_warnings(stage153_genuine_artifact_readiness_tests)
    add_test(NAME stage153_genuine_artifact_readiness_tests COMMAND stage153_genuine_artifact_readiness_tests)
    set_tests_properties(stage153_genuine_artifact_readiness_tests PROPERTIES TIMEOUT 60)

    add_executable(stage154_end_to_end_execution_tests tests/unit/stage154_end_to_end_execution_tests.cpp)
    target_link_libraries(stage154_end_to_end_execution_tests PRIVATE winios_core)
    winios_set_warnings(stage154_end_to_end_execution_tests)
    add_test(NAME stage154_end_to_end_execution_tests COMMAND stage154_end_to_end_execution_tests)
    set_tests_properties(stage154_end_to_end_execution_tests PROPERTIES TIMEOUT 60)

    add_executable(stage155_campaign_audit_tests tests/unit/stage155_campaign_audit_tests.cpp)
    target_link_libraries(stage155_campaign_audit_tests PRIVATE winios_core)
    winios_set_warnings(stage155_campaign_audit_tests)
    add_test(NAME stage155_campaign_audit_tests COMMAND stage155_campaign_audit_tests)
    set_tests_properties(stage155_campaign_audit_tests PROPERTIES TIMEOUT 60)

    add_executable(stage157_xnu_exception_conformance_tests tests/unit/stage157_xnu_exception_conformance_tests.cpp)
    target_link_libraries(stage157_xnu_exception_conformance_tests PRIVATE winios_core)
    winios_set_warnings(stage157_xnu_exception_conformance_tests)
    add_test(NAME stage157_xnu_exception_conformance_tests COMMAND stage157_xnu_exception_conformance_tests)
    set_tests_properties(stage157_xnu_exception_conformance_tests PROPERTIES TIMEOUT 60)

    add_executable(stage158_bsd_syscall_conformance_tests tests/unit/stage158_bsd_syscall_conformance_tests.cpp)
    target_link_libraries(stage158_bsd_syscall_conformance_tests PRIVATE winios_core)
    winios_set_warnings(stage158_bsd_syscall_conformance_tests)
    add_test(NAME stage158_bsd_syscall_conformance_tests COMMAND stage158_bsd_syscall_conformance_tests)
    set_tests_properties(stage158_bsd_syscall_conformance_tests PROPERTIES TIMEOUT 60)

    add_executable(stage159_mach_ipc_conformance_tests tests/unit/stage159_mach_ipc_conformance_tests.cpp)
    target_link_libraries(stage159_mach_ipc_conformance_tests PRIVATE winios_core)
    winios_set_warnings(stage159_mach_ipc_conformance_tests)
    add_test(NAME stage159_mach_ipc_conformance_tests COMMAND stage159_mach_ipc_conformance_tests)
    set_tests_properties(stage159_mach_ipc_conformance_tests PROPERTIES TIMEOUT 60)

    add_executable(stage160_memory_conformance_tests tests/unit/stage160_memory_conformance_tests.cpp)
    target_link_libraries(stage160_memory_conformance_tests PRIVATE winios_core)
    winios_set_warnings(stage160_memory_conformance_tests)
    add_test(NAME stage160_memory_conformance_tests COMMAND stage160_memory_conformance_tests)
    set_tests_properties(stage160_memory_conformance_tests PROPERTIES TIMEOUT 60)

    add_executable(stage161_arm64e_pac_validation_tests tests/unit/stage161_arm64e_pac_validation_tests.cpp)
    target_link_libraries(stage161_arm64e_pac_validation_tests PRIVATE winios_core)
    winios_set_warnings(stage161_arm64e_pac_validation_tests)
    add_test(NAME stage161_arm64e_pac_validation_tests COMMAND stage161_arm64e_pac_validation_tests)
    set_tests_properties(stage161_arm64e_pac_validation_tests PROPERTIES TIMEOUT 60)

    add_executable(stage162_macho_loader_audit_tests tests/unit/stage162_macho_loader_audit_tests.cpp)
    target_link_libraries(stage162_macho_loader_audit_tests PRIVATE winios_core)
    winios_set_warnings(stage162_macho_loader_audit_tests)
    add_test(NAME stage162_macho_loader_audit_tests COMMAND stage162_macho_loader_audit_tests)
    set_tests_properties(stage162_macho_loader_audit_tests PROPERTIES TIMEOUT 60)

    add_executable(stage163_dyld_compatibility_tests tests/unit/stage163_dyld_compatibility_tests.cpp)
    target_link_libraries(stage163_dyld_compatibility_tests PRIVATE winios_core)
    winios_set_warnings(stage163_dyld_compatibility_tests)
    add_test(NAME stage163_dyld_compatibility_tests COMMAND stage163_dyld_compatibility_tests)
    set_tests_properties(stage163_dyld_compatibility_tests PROPERTIES TIMEOUT 60)

    add_executable(stage164_real_artifact_harness_tests tests/unit/stage164_real_artifact_harness_tests.cpp)
    target_link_libraries(stage164_real_artifact_harness_tests PRIVATE winios_core)
    winios_set_warnings(stage164_real_artifact_harness_tests)
    add_test(NAME stage164_real_artifact_harness_tests COMMAND stage164_real_artifact_harness_tests)
    set_tests_properties(stage164_real_artifact_harness_tests PROPERTIES TIMEOUT 60)

    add_executable(stage165_process_thread_conformance_tests tests/unit/stage165_process_thread_conformance_tests.cpp)
    target_link_libraries(stage165_process_thread_conformance_tests PRIVATE winios_core)
    winios_set_warnings(stage165_process_thread_conformance_tests)
    add_test(NAME stage165_process_thread_conformance_tests COMMAND stage165_process_thread_conformance_tests)
    set_tests_properties(stage165_process_thread_conformance_tests PROPERTIES TIMEOUT 60)

    add_executable(stage166_launchd_bootstrap_conformance_tests tests/unit/stage166_launchd_bootstrap_conformance_tests.cpp)
    target_link_libraries(stage166_launchd_bootstrap_conformance_tests PRIVATE winios_core)
    winios_set_warnings(stage166_launchd_bootstrap_conformance_tests)
    add_test(NAME stage166_launchd_bootstrap_conformance_tests COMMAND stage166_launchd_bootstrap_conformance_tests)
    set_tests_properties(stage166_launchd_bootstrap_conformance_tests PROPERTIES TIMEOUT 60)

    add_executable(stage167_genuine_macho_corpus_tests tests/unit/stage167_genuine_macho_corpus_tests.cpp)
    target_link_libraries(stage167_genuine_macho_corpus_tests PRIVATE winios_core)
    winios_set_warnings(stage167_genuine_macho_corpus_tests)
    add_test(NAME stage167_genuine_macho_corpus_tests COMMAND stage167_genuine_macho_corpus_tests)
    set_tests_properties(stage167_genuine_macho_corpus_tests PROPERTIES TIMEOUT 60)

    add_executable(stage168_execution_diagnostics_tests tests/unit/stage168_execution_diagnostics_tests.cpp)
    target_link_libraries(stage168_execution_diagnostics_tests PRIVATE winios_core)
    winios_set_warnings(stage168_execution_diagnostics_tests)
    add_test(NAME stage168_execution_diagnostics_tests COMMAND stage168_execution_diagnostics_tests)
    set_tests_properties(stage168_execution_diagnostics_tests PROPERTIES TIMEOUT 60)

    add_executable(stage169_end_to_end_conformance_tests tests/unit/stage169_end_to_end_conformance_tests.cpp)
    target_link_libraries(stage169_end_to_end_conformance_tests PRIVATE winios_core)
    winios_set_warnings(stage169_end_to_end_conformance_tests)
    add_test(NAME stage169_end_to_end_conformance_tests COMMAND stage169_end_to_end_conformance_tests)
    set_tests_properties(stage169_end_to_end_conformance_tests PROPERTIES TIMEOUT 60)

    add_executable(stage170_independent_release_audit_tests tests/unit/stage170_independent_release_audit_tests.cpp)
    target_link_libraries(stage170_independent_release_audit_tests PRIVATE winios_core)
    winios_set_warnings(stage170_independent_release_audit_tests)
    add_test(NAME stage170_independent_release_audit_tests COMMAND stage170_independent_release_audit_tests)
    set_tests_properties(stage170_independent_release_audit_tests PROPERTIES TIMEOUT 60)

    add_executable(stage172_macho_corpus_tests tests/unit/stage172_macho_corpus_tests.cpp)
    target_link_libraries(stage172_macho_corpus_tests PRIVATE winios_core)
    winios_set_warnings(stage172_macho_corpus_tests)
    add_test(NAME stage172_macho_corpus_tests COMMAND stage172_macho_corpus_tests)
    set_tests_properties(stage172_macho_corpus_tests PROPERTIES TIMEOUT 60)

    add_executable(stage173_real_entry_execution_tests tests/unit/stage173_real_entry_execution_tests.cpp)
    target_link_libraries(stage173_real_entry_execution_tests PRIVATE winios_core)
    winios_set_warnings(stage173_real_entry_execution_tests)
    add_test(NAME stage173_real_entry_execution_tests COMMAND stage173_real_entry_execution_tests)
    set_tests_properties(stage173_real_entry_execution_tests PROPERTIES TIMEOUT 60)

    add_executable(stage174_guest_process_environment_tests tests/unit/stage174_guest_process_environment_tests.cpp)
    target_link_libraries(stage174_guest_process_environment_tests PRIVATE winios_core)
    winios_set_warnings(stage174_guest_process_environment_tests)
    add_test(NAME stage174_guest_process_environment_tests COMMAND stage174_guest_process_environment_tests)
    set_tests_properties(stage174_guest_process_environment_tests PROPERTIES TIMEOUT 60)

    add_executable(stage175_dependency_graph_tests tests/unit/stage175_dependency_graph_tests.cpp)
    target_link_libraries(stage175_dependency_graph_tests PRIVATE winios_core)
    winios_set_warnings(stage175_dependency_graph_tests)
    add_test(NAME stage175_dependency_graph_tests COMMAND stage175_dependency_graph_tests)
    set_tests_properties(stage175_dependency_graph_tests PROPERTIES TIMEOUT 60)

    add_executable(stage176_chained_fixups_tests tests/unit/stage176_chained_fixups_tests.cpp)
    target_link_libraries(stage176_chained_fixups_tests PRIVATE winios_core)
    winios_set_warnings(stage176_chained_fixups_tests)
    add_test(NAME stage176_chained_fixups_tests COMMAND stage176_chained_fixups_tests)
    set_tests_properties(stage176_chained_fixups_tests PROPERTIES TIMEOUT 60)

    add_executable(stage177_symbol_binding_tests tests/unit/stage177_symbol_binding_tests.cpp)
    target_link_libraries(stage177_symbol_binding_tests PRIVATE winios_core)
    winios_set_warnings(stage177_symbol_binding_tests)
    add_test(NAME stage177_symbol_binding_tests COMMAND stage177_symbol_binding_tests)
    set_tests_properties(stage177_symbol_binding_tests PROPERTIES TIMEOUT 60)

    add_executable(stage178_shared_library_mapping_tests tests/unit/stage178_shared_library_mapping_tests.cpp)
    target_link_libraries(stage178_shared_library_mapping_tests PRIVATE winios_core)
    winios_set_warnings(stage178_shared_library_mapping_tests)
    add_test(NAME stage178_shared_library_mapping_tests COMMAND stage178_shared_library_mapping_tests)
    set_tests_properties(stage178_shared_library_mapping_tests PROPERTIES TIMEOUT 60)

    add_executable(stage179_minimal_darwin_runtime_tests tests/unit/stage179_minimal_darwin_runtime_tests.cpp)
    target_link_libraries(stage179_minimal_darwin_runtime_tests PRIVATE winios_core)
    winios_set_warnings(stage179_minimal_darwin_runtime_tests)
    add_test(NAME stage179_minimal_darwin_runtime_tests COMMAND stage179_minimal_darwin_runtime_tests)
    set_tests_properties(stage179_minimal_darwin_runtime_tests PROPERTIES TIMEOUT 60)

    add_executable(stage180_bsd_syscall_expansion_tests tests/unit/stage180_bsd_syscall_expansion_tests.cpp)
    target_link_libraries(stage180_bsd_syscall_expansion_tests PRIVATE winios_core)
    winios_set_warnings(stage180_bsd_syscall_expansion_tests)
    add_test(NAME stage180_bsd_syscall_expansion_tests COMMAND stage180_bsd_syscall_expansion_tests)
    set_tests_properties(stage180_bsd_syscall_expansion_tests PROPERTIES TIMEOUT 60)

    add_executable(stage181_mach_ipc_guest_integration_tests tests/unit/stage181_mach_ipc_guest_integration_tests.cpp)
    target_link_libraries(stage181_mach_ipc_guest_integration_tests PRIVATE winios_core)
    winios_set_warnings(stage181_mach_ipc_guest_integration_tests)
    add_test(NAME stage181_mach_ipc_guest_integration_tests COMMAND stage181_mach_ipc_guest_integration_tests)
    set_tests_properties(stage181_mach_ipc_guest_integration_tests PROPERTIES TIMEOUT 60)

    add_executable(stage182_vfs_runtime_integration_tests tests/unit/stage182_vfs_runtime_integration_tests.cpp)
    target_link_libraries(stage182_vfs_runtime_integration_tests PRIVATE winios_core)
    winios_set_warnings(stage182_vfs_runtime_integration_tests)
    add_test(NAME stage182_vfs_runtime_integration_tests COMMAND stage182_vfs_runtime_integration_tests)
    set_tests_properties(stage182_vfs_runtime_integration_tests PROPERTIES TIMEOUT 60)

    add_executable(stage183_process_thread_execution_tests tests/unit/stage183_process_thread_execution_tests.cpp)
    target_link_libraries(stage183_process_thread_execution_tests PRIVATE winios_core)
    winios_set_warnings(stage183_process_thread_execution_tests)
    add_test(NAME stage183_process_thread_execution_tests COMMAND stage183_process_thread_execution_tests)
    set_tests_properties(stage183_process_thread_execution_tests PROPERTIES TIMEOUT 60)

    add_executable(stage184_real_macho_smoke_tests tests/unit/stage184_real_macho_smoke_tests.cpp)
    target_link_libraries(stage184_real_macho_smoke_tests PRIVATE winios_core)
    winios_set_warnings(stage184_real_macho_smoke_tests)
    add_test(NAME stage184_real_macho_smoke_tests COMMAND stage184_real_macho_smoke_tests)
    set_tests_properties(stage184_real_macho_smoke_tests PROPERTIES TIMEOUT 60)

    add_executable(stage185_real_dependency_execution_tests tests/unit/stage185_real_dependency_execution_tests.cpp)
    target_link_libraries(stage185_real_dependency_execution_tests PRIVATE winios_core)
    winios_set_warnings(stage185_real_dependency_execution_tests)
    add_test(NAME stage185_real_dependency_execution_tests COMMAND stage185_real_dependency_execution_tests)
    set_tests_properties(stage185_real_dependency_execution_tests PROPERTIES TIMEOUT 60)

    add_executable(stage186_real_file_memory_tests tests/unit/stage186_real_file_memory_tests.cpp)
    target_link_libraries(stage186_real_file_memory_tests PRIVATE winios_core)
    winios_set_warnings(stage186_real_file_memory_tests)
    add_test(NAME stage186_real_file_memory_tests COMMAND stage186_real_file_memory_tests)
    set_tests_properties(stage186_real_file_memory_tests PROPERTIES TIMEOUT 60)

    add_executable(stage187_multi_image_execution_tests tests/unit/stage187_multi_image_execution_tests.cpp)
    target_link_libraries(stage187_multi_image_execution_tests PRIVATE winios_core)
    winios_set_warnings(stage187_multi_image_execution_tests)
    add_test(NAME stage187_multi_image_execution_tests COMMAND stage187_multi_image_execution_tests)
    set_tests_properties(stage187_multi_image_execution_tests PROPERTIES TIMEOUT 60)

    add_executable(stage188_instruction_execution_evidence_tests tests/unit/stage188_instruction_execution_evidence_tests.cpp)
    target_link_libraries(stage188_instruction_execution_evidence_tests PRIVATE winios_core)
    winios_set_warnings(stage188_instruction_execution_evidence_tests)
    add_test(NAME stage188_instruction_execution_evidence_tests COMMAND stage188_instruction_execution_evidence_tests)
    set_tests_properties(stage188_instruction_execution_evidence_tests PROPERTIES TIMEOUT 60)

    add_executable(stage189_runtime_reliability_tests tests/unit/stage189_runtime_reliability_tests.cpp)
    target_link_libraries(stage189_runtime_reliability_tests PRIVATE winios_core)
    winios_set_warnings(stage189_runtime_reliability_tests)
    add_test(NAME stage189_runtime_reliability_tests COMMAND stage189_runtime_reliability_tests)
    set_tests_properties(stage189_runtime_reliability_tests PROPERTIES TIMEOUT 60)

    add_executable(stage190_independent_release_audit_tests tests/unit/stage190_independent_release_audit_tests.cpp)
    target_link_libraries(stage190_independent_release_audit_tests PRIVATE winios_core)
    winios_set_warnings(stage190_independent_release_audit_tests)
    add_test(NAME stage190_independent_release_audit_tests COMMAND stage190_independent_release_audit_tests)
    set_tests_properties(stage190_independent_release_audit_tests PROPERTIES TIMEOUT 60)

    add_executable(stage199_replay_and_reliability_tests tests/unit/stage199_replay_and_reliability_tests.cpp)
    target_link_libraries(stage199_replay_and_reliability_tests PRIVATE winios_core)
    winios_set_warnings(stage199_replay_and_reliability_tests)
    add_test(NAME stage199_replay_and_reliability_tests COMMAND stage199_replay_and_reliability_tests)
    set_tests_properties(stage199_replay_and_reliability_tests PROPERTIES TIMEOUT 60)

    add_executable(stage_r3_real_artifact_execution_tests tests/unit/stage_r3_real_artifact_execution_tests.cpp)
    target_link_libraries(stage_r3_real_artifact_execution_tests PRIVATE winios_core)
    winios_set_warnings(stage_r3_real_artifact_execution_tests)
    add_test(NAME stage_r3_real_artifact_execution_tests COMMAND stage_r3_real_artifact_execution_tests)
    set_tests_properties(stage_r3_real_artifact_execution_tests PROPERTIES TIMEOUT 60)

    add_executable(adr_adrp_conformance_tests tests/unit/adr_adrp_conformance_tests.cpp)
    target_link_libraries(adr_adrp_conformance_tests PRIVATE winios_core)
    winios_set_warnings(adr_adrp_conformance_tests)
    add_test(NAME adr_adrp_conformance_tests COMMAND adr_adrp_conformance_tests)
    set_tests_properties(adr_adrp_conformance_tests PROPERTIES TIMEOUT 60)

    add_executable(stage_s1_compiler_generated_execution_tests tests/unit/stage_s1_compiler_generated_execution_tests.cpp)
    target_link_libraries(stage_s1_compiler_generated_execution_tests PRIVATE winios_core)
    winios_set_warnings(stage_s1_compiler_generated_execution_tests)
    add_test(NAME stage_s1_compiler_generated_execution_tests COMMAND stage_s1_compiler_generated_execution_tests)
    set_tests_properties(stage_s1_compiler_generated_execution_tests PROPERTIES TIMEOUT 60)

    add_executable(stage_s2_real_dylib_execution_tests tests/unit/stage_s2_real_dylib_execution_tests.cpp)
    target_link_libraries(stage_s2_real_dylib_execution_tests PRIVATE winios_core)
    winios_set_warnings(stage_s2_real_dylib_execution_tests)
    add_test(NAME stage_s2_real_dylib_execution_tests COMMAND stage_s2_real_dylib_execution_tests)
    set_tests_properties(stage_s2_real_dylib_execution_tests PROPERTIES TIMEOUT 60)

    add_executable(stage_t0_stack_protector_tests tests/unit/stage_t0_stack_protector_tests.cpp)
    target_link_libraries(stage_t0_stack_protector_tests PRIVATE winios_core)
    winios_set_warnings(stage_t0_stack_protector_tests)
    add_test(NAME stage_t0_stack_protector_tests COMMAND stage_t0_stack_protector_tests)
    set_tests_properties(stage_t0_stack_protector_tests PROPERTIES TIMEOUT 60)

    add_executable(stage_t1_ios_target_tests tests/unit/stage_t1_ios_target_tests.cpp)
    target_link_libraries(stage_t1_ios_target_tests PRIVATE winios_core)
    winios_set_warnings(stage_t1_ios_target_tests)
    add_test(NAME stage_t1_ios_target_tests COMMAND stage_t1_ios_target_tests)
    set_tests_properties(stage_t1_ios_target_tests PROPERTIES TIMEOUT 60)

    add_executable(stage_t2_three_image_chain_tests tests/unit/stage_t2_three_image_chain_tests.cpp)
    target_link_libraries(stage_t2_three_image_chain_tests PRIVATE winios_core)
    winios_set_warnings(stage_t2_three_image_chain_tests)
    add_test(NAME stage_t2_three_image_chain_tests COMMAND stage_t2_three_image_chain_tests)
    set_tests_properties(stage_t2_three_image_chain_tests PROPERTIES TIMEOUT 60)

    add_executable(stage_t3_initializers_and_tlv_tests tests/unit/stage_t3_initializers_and_tlv_tests.cpp)
    target_link_libraries(stage_t3_initializers_and_tlv_tests PRIVATE winios_core)
    winios_set_warnings(stage_t3_initializers_and_tlv_tests)
    add_test(NAME stage_t3_initializers_and_tlv_tests COMMAND stage_t3_initializers_and_tlv_tests)
    set_tests_properties(stage_t3_initializers_and_tlv_tests PROPERTIES TIMEOUT 60)

    add_executable(stage_t4_arm64e_probe_tests tests/unit/stage_t4_arm64e_probe_tests.cpp)
    target_link_libraries(stage_t4_arm64e_probe_tests PRIVATE winios_core)
    winios_set_warnings(stage_t4_arm64e_probe_tests)
    add_test(NAME stage_t4_arm64e_probe_tests COMMAND stage_t4_arm64e_probe_tests)
    set_tests_properties(stage_t4_arm64e_probe_tests PROPERTIES TIMEOUT 60)

    add_executable(stage_u1_guest_minidyld_tests tests/unit/stage_u1_guest_minidyld_tests.cpp)
    target_link_libraries(stage_u1_guest_minidyld_tests PRIVATE winios_core)
    winios_set_warnings(stage_u1_guest_minidyld_tests)
    add_test(NAME stage_u1_guest_minidyld_tests COMMAND stage_u1_guest_minidyld_tests)
    set_tests_properties(stage_u1_guest_minidyld_tests PROPERTIES TIMEOUT 60)

    add_executable(stage_u2_libsystem_lite_tests tests/unit/stage_u2_libsystem_lite_tests.cpp)
    target_link_libraries(stage_u2_libsystem_lite_tests PRIVATE winios_core)
    winios_set_warnings(stage_u2_libsystem_lite_tests)
    add_test(NAME stage_u2_libsystem_lite_tests COMMAND stage_u2_libsystem_lite_tests)
    set_tests_properties(stage_u2_libsystem_lite_tests PROPERTIES TIMEOUT 60)

    add_executable(stage_u3_real_mach_trap_tests tests/unit/stage_u3_real_mach_trap_tests.cpp)
    target_link_libraries(stage_u3_real_mach_trap_tests PRIVATE winios_core)
    winios_set_warnings(stage_u3_real_mach_trap_tests)
    add_test(NAME stage_u3_real_mach_trap_tests COMMAND stage_u3_real_mach_trap_tests)
    set_tests_properties(stage_u3_real_mach_trap_tests PROPERTIES TIMEOUT 60)

    add_executable(stage_v0_chained_fixups_tests tests/unit/stage_v0_chained_fixups_tests.cpp)
    target_link_libraries(stage_v0_chained_fixups_tests PRIVATE winios_core)
    winios_set_warnings(stage_v0_chained_fixups_tests)
    add_test(NAME stage_v0_chained_fixups_tests COMMAND stage_v0_chained_fixups_tests)
    set_tests_properties(stage_v0_chained_fixups_tests PROPERTIES TIMEOUT 60)

    add_executable(stage_v1_userspace_memory_model_tests tests/unit/stage_v1_userspace_memory_model_tests.cpp)
    target_link_libraries(stage_v1_userspace_memory_model_tests PRIVATE winios_core)
    winios_set_warnings(stage_v1_userspace_memory_model_tests)
    add_test(NAME stage_v1_userspace_memory_model_tests COMMAND stage_v1_userspace_memory_model_tests)
    set_tests_properties(stage_v1_userspace_memory_model_tests PROPERTIES TIMEOUT 60)

    add_executable(diff_winios_runner tests/tools/diff_cpu/diff_winios_runner.cpp)
    target_link_libraries(diff_winios_runner PRIVATE winios_core)
    winios_set_warnings(diff_winios_runner)

    add_executable(stage_v2_differential_cpu_tests tests/unit/stage_v2_differential_cpu_tests.cpp)
    target_link_libraries(stage_v2_differential_cpu_tests PRIVATE winios_core)
    winios_set_warnings(stage_v2_differential_cpu_tests)
    add_test(NAME stage_v2_differential_cpu_tests COMMAND stage_v2_differential_cpu_tests)
    set_tests_properties(stage_v2_differential_cpu_tests PROPERTIES TIMEOUT 60)

    add_executable(stage_v3_large_opensource_tests tests/unit/stage_v3_large_opensource_tests.cpp)
    target_link_libraries(stage_v3_large_opensource_tests PRIVATE winios_core)
    winios_set_warnings(stage_v3_large_opensource_tests)
    add_test(NAME stage_v3_large_opensource_tests COMMAND stage_v3_large_opensource_tests)
    set_tests_properties(stage_v3_large_opensource_tests PROPERTIES TIMEOUT 120)

    add_executable(stage_192_2_macho_hardening_tests tests/unit/stage_192_2_macho_hardening_tests.cpp)
    target_link_libraries(stage_192_2_macho_hardening_tests PRIVATE winios_core)
    winios_set_warnings(stage_192_2_macho_hardening_tests)
    add_test(NAME stage_192_2_macho_hardening_tests COMMAND stage_192_2_macho_hardening_tests)
    set_tests_properties(stage_192_2_macho_hardening_tests PROPERTIES TIMEOUT 60)

    add_executable(stage_192_3_chained_fixups_conformance_tests tests/unit/stage_192_3_chained_fixups_conformance_tests.cpp)
    target_link_libraries(stage_192_3_chained_fixups_conformance_tests PRIVATE winios_core)
    winios_set_warnings(stage_192_3_chained_fixups_conformance_tests)
    add_test(NAME stage_192_3_chained_fixups_conformance_tests COMMAND stage_192_3_chained_fixups_conformance_tests)
    set_tests_properties(stage_192_3_chained_fixups_conformance_tests PROPERTIES TIMEOUT 60)

    add_executable(stage_192_4_dyld_binding_tests tests/unit/stage_192_4_dyld_binding_tests.cpp)
    target_link_libraries(stage_192_4_dyld_binding_tests PRIVATE winios_core)
    winios_set_warnings(stage_192_4_dyld_binding_tests)
    add_test(NAME stage_192_4_dyld_binding_tests COMMAND stage_192_4_dyld_binding_tests)
    set_tests_properties(stage_192_4_dyld_binding_tests PROPERTIES TIMEOUT 60)

    add_executable(stage_192_5_multi_image_graph_tests tests/unit/stage_192_5_multi_image_graph_tests.cpp)
    target_link_libraries(stage_192_5_multi_image_graph_tests PRIVATE winios_core)
    winios_set_warnings(stage_192_5_multi_image_graph_tests)
    add_test(NAME stage_192_5_multi_image_graph_tests COMMAND stage_192_5_multi_image_graph_tests)
    set_tests_properties(stage_192_5_multi_image_graph_tests PROPERTIES TIMEOUT 60)

    add_executable(stage_192_6_libsystem_abi_tests tests/unit/stage_192_6_libsystem_abi_tests.cpp)
    target_link_libraries(stage_192_6_libsystem_abi_tests PRIVATE winios_core)
    winios_set_warnings(stage_192_6_libsystem_abi_tests)
    add_test(NAME stage_192_6_libsystem_abi_tests COMMAND stage_192_6_libsystem_abi_tests)
    set_tests_properties(stage_192_6_libsystem_abi_tests PROPERTIES TIMEOUT 60)

    add_executable(stage_192_7_virtual_memory_tests tests/unit/stage_192_7_virtual_memory_tests.cpp)
    target_link_libraries(stage_192_7_virtual_memory_tests PRIVATE winios_core)
    winios_set_warnings(stage_192_7_virtual_memory_tests)
    add_test(NAME stage_192_7_virtual_memory_tests COMMAND stage_192_7_virtual_memory_tests)
    set_tests_properties(stage_192_7_virtual_memory_tests PROPERTIES TIMEOUT 60)

    add_executable(stage_192_8_bsd_syscall_tests tests/unit/stage_192_8_bsd_syscall_tests.cpp)
    target_link_libraries(stage_192_8_bsd_syscall_tests PRIVATE winios_core)
    winios_set_warnings(stage_192_8_bsd_syscall_tests)
    add_test(NAME stage_192_8_bsd_syscall_tests COMMAND stage_192_8_bsd_syscall_tests)
    set_tests_properties(stage_192_8_bsd_syscall_tests PROPERTIES TIMEOUT 60)

    add_executable(stage_192_9_vfs_tests tests/unit/stage_192_9_vfs_tests.cpp)
    target_link_libraries(stage_192_9_vfs_tests PRIVATE winios_core)
    winios_set_warnings(stage_192_9_vfs_tests)
    add_test(NAME stage_192_9_vfs_tests COMMAND stage_192_9_vfs_tests)
    set_tests_properties(stage_192_9_vfs_tests PROPERTIES TIMEOUT 60)

    add_executable(stage_192_10_mach_ipc_tests tests/unit/stage_192_10_mach_ipc_tests.cpp)
    target_link_libraries(stage_192_10_mach_ipc_tests PRIVATE winios_core)
    winios_set_warnings(stage_192_10_mach_ipc_tests)
    add_test(NAME stage_192_10_mach_ipc_tests COMMAND stage_192_10_mach_ipc_tests)
    set_tests_properties(stage_192_10_mach_ipc_tests PROPERTIES TIMEOUT 60)

    add_executable(stage_192_11_threads_tls_tests tests/unit/stage_192_11_threads_tls_tests.cpp)
    target_link_libraries(stage_192_11_threads_tls_tests PRIVATE winios_core)
    winios_set_warnings(stage_192_11_threads_tls_tests)
    add_test(NAME stage_192_11_threads_tls_tests COMMAND stage_192_11_threads_tls_tests)
    set_tests_properties(stage_192_11_threads_tls_tests PROPERTIES TIMEOUT 60)

    add_executable(stage_192_12_process_lifecycle_tests tests/unit/stage_192_12_process_lifecycle_tests.cpp)
    target_link_libraries(stage_192_12_process_lifecycle_tests PRIVATE winios_core)
    winios_set_warnings(stage_192_12_process_lifecycle_tests)
    add_test(NAME stage_192_12_process_lifecycle_tests COMMAND stage_192_12_process_lifecycle_tests)
    set_tests_properties(stage_192_12_process_lifecycle_tests PROPERTIES TIMEOUT 60)

    add_executable(stage_192_13_pac_boundary_tests tests/unit/stage_192_13_pac_boundary_tests.cpp)
    target_link_libraries(stage_192_13_pac_boundary_tests PRIVATE winios_core)
    winios_set_warnings(stage_192_13_pac_boundary_tests)
    add_test(NAME stage_192_13_pac_boundary_tests COMMAND stage_192_13_pac_boundary_tests)
    set_tests_properties(stage_192_13_pac_boundary_tests PROPERTIES TIMEOUT 60)

    add_executable(stage_192_14_execution_tracing_tests tests/unit/stage_192_14_execution_tracing_tests.cpp)
    target_link_libraries(stage_192_14_execution_tracing_tests PRIVATE winios_core)
    winios_set_warnings(stage_192_14_execution_tracing_tests)
    add_test(NAME stage_192_14_execution_tracing_tests COMMAND stage_192_14_execution_tracing_tests)
    set_tests_properties(stage_192_14_execution_tracing_tests PROPERTIES TIMEOUT 60)

    add_executable(stage_192_16_integrated_conformance_tests tests/unit/stage_192_16_integrated_conformance_tests.cpp)
    target_link_libraries(stage_192_16_integrated_conformance_tests PRIVATE winios_core)
    winios_set_warnings(stage_192_16_integrated_conformance_tests)
    add_test(NAME stage_192_16_integrated_conformance_tests COMMAND stage_192_16_integrated_conformance_tests)
    set_tests_properties(stage_192_16_integrated_conformance_tests PROPERTIES TIMEOUT 60)

    # Campaign 193 Tests
    add_executable(stage193_1_execution_level_tests tests/unit/stage193_1_execution_level_tests.cpp)
    target_link_libraries(stage193_1_execution_level_tests PRIVATE winios_core)
    winios_set_warnings(stage193_1_execution_level_tests)
    add_test(NAME stage193_1_execution_level_tests COMMAND stage193_1_execution_level_tests)
    set_tests_properties(stage193_1_execution_level_tests PROPERTIES TIMEOUT 60)

    add_executable(stage193_2_exception_entry_tests tests/unit/stage193_2_exception_entry_tests.cpp)
    target_link_libraries(stage193_2_exception_entry_tests PRIVATE winios_core)
    winios_set_warnings(stage193_2_exception_entry_tests)
    add_test(NAME stage193_2_exception_entry_tests COMMAND stage193_2_exception_entry_tests)
    set_tests_properties(stage193_2_exception_entry_tests PROPERTIES TIMEOUT 60)

    add_executable(stage193_3_syndrome_register_tests tests/unit/stage193_3_syndrome_register_tests.cpp)
    target_link_libraries(stage193_3_syndrome_register_tests PRIVATE winios_core)
    winios_set_warnings(stage193_3_syndrome_register_tests)
    add_test(NAME stage193_3_syndrome_register_tests COMMAND stage193_3_syndrome_register_tests)
    set_tests_properties(stage193_3_syndrome_register_tests PROPERTIES TIMEOUT 60)

    add_executable(stage193_4_vector_table_tests tests/unit/stage193_4_vector_table_tests.cpp)
    target_link_libraries(stage193_4_vector_table_tests PRIVATE winios_core)
    winios_set_warnings(stage193_4_vector_table_tests)
    add_test(NAME stage193_4_vector_table_tests COMMAND stage193_4_vector_table_tests)
    set_tests_properties(stage193_4_vector_table_tests PROPERTIES TIMEOUT 60)

    add_executable(stage193_5_eret_return_tests tests/unit/stage193_5_eret_return_tests.cpp)
    target_link_libraries(stage193_5_eret_return_tests PRIVATE winios_core)
    winios_set_warnings(stage193_5_eret_return_tests)
    add_test(NAME stage193_5_eret_return_tests COMMAND stage193_5_eret_return_tests)
    set_tests_properties(stage193_5_eret_return_tests PROPERTIES TIMEOUT 60)

    add_executable(stage193_6_sysreg_privilege_tests tests/unit/stage193_6_sysreg_privilege_tests.cpp)
    target_link_libraries(stage193_6_sysreg_privilege_tests PRIVATE winios_core)
    winios_set_warnings(stage193_6_sysreg_privilege_tests)
    add_test(NAME stage193_6_sysreg_privilege_tests COMMAND stage193_6_sysreg_privilege_tests)
    set_tests_properties(stage193_6_sysreg_privilege_tests PROPERTIES TIMEOUT 60)

    add_executable(stage193_7_mmu_translation_fault_tests tests/unit/stage193_7_mmu_translation_fault_tests.cpp)
    target_link_libraries(stage193_7_mmu_translation_fault_tests PRIVATE winios_core)
    winios_set_warnings(stage193_7_mmu_translation_fault_tests)
    add_test(NAME stage193_7_mmu_translation_fault_tests COMMAND stage193_7_mmu_translation_fault_tests)
    set_tests_properties(stage193_7_mmu_translation_fault_tests PROPERTIES TIMEOUT 60)

    add_executable(stage193_8_tlb_invalidation_tests tests/unit/stage193_8_tlb_invalidation_tests.cpp)
    target_link_libraries(stage193_8_tlb_invalidation_tests PRIVATE winios_core)
    winios_set_warnings(stage193_8_tlb_invalidation_tests)
    add_test(NAME stage193_8_tlb_invalidation_tests COMMAND stage193_8_tlb_invalidation_tests)
    set_tests_properties(stage193_8_tlb_invalidation_tests PROPERTIES TIMEOUT 60)

    add_executable(stage193_9_asid_isolation_tests tests/unit/stage193_9_asid_isolation_tests.cpp)
    target_link_libraries(stage193_9_asid_isolation_tests PRIVATE winios_core)
    winios_set_warnings(stage193_9_asid_isolation_tests)
    add_test(NAME stage193_9_asid_isolation_tests COMMAND stage193_9_asid_isolation_tests)
    set_tests_properties(stage193_9_asid_isolation_tests PROPERTIES TIMEOUT 60)

    add_executable(stage193_10_memory_protection_tests tests/unit/stage193_10_memory_protection_tests.cpp)
    target_link_libraries(stage193_10_memory_protection_tests PRIVATE winios_core)
    winios_set_warnings(stage193_10_memory_protection_tests)
    add_test(NAME stage193_10_memory_protection_tests COMMAND stage193_10_memory_protection_tests)
    set_tests_properties(stage193_10_memory_protection_tests PROPERTIES TIMEOUT 60)

    add_executable(stage193_11_stack_management_tests tests/unit/stage193_11_stack_management_tests.cpp)
    target_link_libraries(stage193_11_stack_management_tests PRIVATE winios_core)
    winios_set_warnings(stage193_11_stack_management_tests)
    add_test(NAME stage193_11_stack_management_tests COMMAND stage193_11_stack_management_tests)
    set_tests_properties(stage193_11_stack_management_tests PROPERTIES TIMEOUT 60)

    add_executable(stage193_12_gic_delivery_tests tests/unit/stage193_12_gic_delivery_tests.cpp)
    target_link_libraries(stage193_12_gic_delivery_tests PRIVATE winios_core)
    winios_set_warnings(stage193_12_gic_delivery_tests)
    add_test(NAME stage193_12_gic_delivery_tests COMMAND stage193_12_gic_delivery_tests)
    set_tests_properties(stage193_12_gic_delivery_tests PROPERTIES TIMEOUT 60)

    add_executable(stage193_13_irq_routing_tests tests/unit/stage193_13_irq_routing_tests.cpp)
    target_link_libraries(stage193_13_irq_routing_tests PRIVATE winios_core)
    winios_set_warnings(stage193_13_irq_routing_tests)
    add_test(NAME stage193_13_irq_routing_tests COMMAND stage193_13_irq_routing_tests)
    set_tests_properties(stage193_13_irq_routing_tests PROPERTIES TIMEOUT 60)

    add_executable(stage193_14_virtual_timer_tests tests/unit/stage193_14_virtual_timer_tests.cpp)
    target_link_libraries(stage193_14_virtual_timer_tests PRIVATE winios_core)
    winios_set_warnings(stage193_14_virtual_timer_tests)
    add_test(NAME stage193_14_virtual_timer_tests COMMAND stage193_14_virtual_timer_tests)
    set_tests_properties(stage193_14_virtual_timer_tests PROPERTIES TIMEOUT 60)

    add_executable(stage193_15_smp_exception_tests tests/unit/stage193_15_smp_exception_tests.cpp)
    target_link_libraries(stage193_15_smp_exception_tests PRIVATE winios_core)
    winios_set_warnings(stage193_15_smp_exception_tests)
    add_test(NAME stage193_15_smp_exception_tests COMMAND stage193_15_smp_exception_tests)
    set_tests_properties(stage193_15_smp_exception_tests PROPERTIES TIMEOUT 60)

    add_executable(stage193_16_synthetic_kernel_tests tests/unit/stage193_16_synthetic_kernel_tests.cpp)
    target_link_libraries(stage193_16_synthetic_kernel_tests PRIVATE winios_core)
    winios_set_warnings(stage193_16_synthetic_kernel_tests)
    add_test(NAME stage193_16_synthetic_kernel_tests COMMAND stage193_16_synthetic_kernel_tests)
    set_tests_properties(stage193_16_synthetic_kernel_tests PROPERTIES TIMEOUT 60)

    add_executable(stage193_17_kernel_integration_tests tests/unit/stage193_17_kernel_integration_tests.cpp)
    target_link_libraries(stage193_17_kernel_integration_tests PRIVATE winios_core)
    winios_set_warnings(stage193_17_kernel_integration_tests)
    add_test(NAME stage193_17_kernel_integration_tests COMMAND stage193_17_kernel_integration_tests)
    set_tests_properties(stage193_17_kernel_integration_tests PROPERTIES TIMEOUT 60)

    add_executable(stage194_1_kernel_boot_contract_tests tests/unit/stage194_1_kernel_boot_contract_tests.cpp)
    target_link_libraries(stage194_1_kernel_boot_contract_tests PRIVATE winios_core)
    winios_set_warnings(stage194_1_kernel_boot_contract_tests)
    add_test(NAME stage194_1_kernel_boot_contract_tests COMMAND stage194_1_kernel_boot_contract_tests)
    set_tests_properties(stage194_1_kernel_boot_contract_tests PROPERTIES TIMEOUT 60)

    add_executable(stage194_2_kernel_memory_layout_tests tests/unit/stage194_2_kernel_memory_layout_tests.cpp)
    target_link_libraries(stage194_2_kernel_memory_layout_tests PRIVATE winios_core)
    winios_set_warnings(stage194_2_kernel_memory_layout_tests)
    add_test(NAME stage194_2_kernel_memory_layout_tests COMMAND stage194_2_kernel_memory_layout_tests)
    set_tests_properties(stage194_2_kernel_memory_layout_tests PROPERTIES TIMEOUT 60)

    add_executable(stage194_3_physical_allocator_tests tests/unit/stage194_3_physical_allocator_tests.cpp)
    target_link_libraries(stage194_3_physical_allocator_tests PRIVATE winios_core)
    winios_set_warnings(stage194_3_physical_allocator_tests)
    add_test(NAME stage194_3_physical_allocator_tests COMMAND stage194_3_physical_allocator_tests)
    set_tests_properties(stage194_3_physical_allocator_tests PROPERTIES TIMEOUT 60)

    add_executable(stage194_4_virtual_page_table_tests tests/unit/stage194_4_virtual_page_table_tests.cpp)
    target_link_libraries(stage194_4_virtual_page_table_tests PRIVATE winios_core)
    winios_set_warnings(stage194_4_virtual_page_table_tests)
    add_test(NAME stage194_4_virtual_page_table_tests COMMAND stage194_4_virtual_page_table_tests)
    set_tests_properties(stage194_4_virtual_page_table_tests PROPERTIES TIMEOUT 60)

    add_executable(stage194_5_demand_paging_tests tests/unit/stage194_5_demand_paging_tests.cpp)
    target_link_libraries(stage194_5_demand_paging_tests PRIVATE winios_core)
    winios_set_warnings(stage194_5_demand_paging_tests)
    add_test(NAME stage194_5_demand_paging_tests COMMAND stage194_5_demand_paging_tests)
    set_tests_properties(stage194_5_demand_paging_tests PROPERTIES TIMEOUT 60)

    add_executable(stage194_6_kernel_heap_tests tests/unit/stage194_6_kernel_heap_tests.cpp)
    target_link_libraries(stage194_6_kernel_heap_tests PRIVATE winios_core)
    winios_set_warnings(stage194_6_kernel_heap_tests)
    add_test(NAME stage194_6_kernel_heap_tests COMMAND stage194_6_kernel_heap_tests)
    set_tests_properties(stage194_6_kernel_heap_tests PROPERTIES TIMEOUT 60)

    add_executable(stage194_7_thread_lifecycle_tests tests/unit/stage194_7_thread_lifecycle_tests.cpp)
    target_link_libraries(stage194_7_thread_lifecycle_tests PRIVATE winios_core)
    winios_set_warnings(stage194_7_thread_lifecycle_tests)
    add_test(NAME stage194_7_thread_lifecycle_tests COMMAND stage194_7_thread_lifecycle_tests)
    set_tests_properties(stage194_7_thread_lifecycle_tests PROPERTIES TIMEOUT 60)

    add_executable(stage194_8_context_switch_tests tests/unit/stage194_8_context_switch_tests.cpp)
    target_link_libraries(stage194_8_context_switch_tests PRIVATE winios_core)
    winios_set_warnings(stage194_8_context_switch_tests)
    add_test(NAME stage194_8_context_switch_tests COMMAND stage194_8_context_switch_tests)
    set_tests_properties(stage194_8_context_switch_tests PROPERTIES TIMEOUT 60)

    add_executable(stage194_9_guest_scheduler_tests tests/unit/stage194_9_guest_scheduler_tests.cpp)
    target_link_libraries(stage194_9_guest_scheduler_tests PRIVATE winios_core)
    winios_set_warnings(stage194_9_guest_scheduler_tests)
    add_test(NAME stage194_9_guest_scheduler_tests COMMAND stage194_9_guest_scheduler_tests)
    set_tests_properties(stage194_9_guest_scheduler_tests PROPERTIES TIMEOUT 60)

    add_executable(stage194_10_preemption_tests tests/unit/stage194_10_preemption_tests.cpp)
    target_link_libraries(stage194_10_preemption_tests PRIVATE winios_core)
    winios_set_warnings(stage194_10_preemption_tests)
    add_test(NAME stage194_10_preemption_tests COMMAND stage194_10_preemption_tests)
    set_tests_properties(stage194_10_preemption_tests PROPERTIES TIMEOUT 60)

    add_executable(stage194_11_smp_scheduler_tests tests/unit/stage194_11_smp_scheduler_tests.cpp)
    target_link_libraries(stage194_11_smp_scheduler_tests PRIVATE winios_core)
    winios_set_warnings(stage194_11_smp_scheduler_tests)
    add_test(NAME stage194_11_smp_scheduler_tests COMMAND stage194_11_smp_scheduler_tests)
    set_tests_properties(stage194_11_smp_scheduler_tests PROPERTIES TIMEOUT 60)

    add_executable(stage194_12_sync_primitives_tests tests/unit/stage194_12_sync_primitives_tests.cpp)
    target_link_libraries(stage194_12_sync_primitives_tests PRIVATE winios_core)
    winios_set_warnings(stage194_12_sync_primitives_tests)
    add_test(NAME stage194_12_sync_primitives_tests COMMAND stage194_12_sync_primitives_tests)
    set_tests_properties(stage194_12_sync_primitives_tests PROPERTIES TIMEOUT 60)

    add_executable(stage194_13_syscall_dispatch_tests tests/unit/stage194_13_syscall_dispatch_tests.cpp)
    target_link_libraries(stage194_13_syscall_dispatch_tests PRIVATE winios_core)
    winios_set_warnings(stage194_13_syscall_dispatch_tests)
    add_test(NAME stage194_13_syscall_dispatch_tests COMMAND stage194_13_syscall_dispatch_tests)
    set_tests_properties(stage194_13_syscall_dispatch_tests PROPERTIES TIMEOUT 60)

    add_executable(stage194_14_kernel_ipc_tests tests/unit/stage194_14_kernel_ipc_tests.cpp)
    target_link_libraries(stage194_14_kernel_ipc_tests PRIVATE winios_core)
    winios_set_warnings(stage194_14_kernel_ipc_tests)
    add_test(NAME stage194_14_kernel_ipc_tests COMMAND stage194_14_kernel_ipc_tests)
    set_tests_properties(stage194_14_kernel_ipc_tests PROPERTIES TIMEOUT 60)

    add_executable(stage194_15_handle_management_tests tests/unit/stage194_15_handle_management_tests.cpp)
    target_link_libraries(stage194_15_handle_management_tests PRIVATE winios_core)
    winios_set_warnings(stage194_15_handle_management_tests)
    add_test(NAME stage194_15_handle_management_tests COMMAND stage194_15_handle_management_tests)
    set_tests_properties(stage194_15_handle_management_tests PROPERTIES TIMEOUT 60)

    add_executable(stage194_16_device_drivers_tests tests/unit/stage194_16_device_drivers_tests.cpp)
    target_link_libraries(stage194_16_device_drivers_tests PRIVATE winios_core)
    winios_set_warnings(stage194_16_device_drivers_tests)
    add_test(NAME stage194_16_device_drivers_tests COMMAND stage194_16_device_drivers_tests)
    set_tests_properties(stage194_16_device_drivers_tests PROPERTIES TIMEOUT 60)

    add_executable(stage194_17_kernel_diagnostics_tests tests/unit/stage194_17_kernel_diagnostics_tests.cpp)
    target_link_libraries(stage194_17_kernel_diagnostics_tests PRIVATE winios_core)
    winios_set_warnings(stage194_17_kernel_diagnostics_tests)
    add_test(NAME stage194_17_kernel_diagnostics_tests COMMAND stage194_17_kernel_diagnostics_tests)
    set_tests_properties(stage194_17_kernel_diagnostics_tests PROPERTIES TIMEOUT 60)

    add_executable(stage194_18_workload_corpus_tests tests/unit/stage194_18_workload_corpus_tests.cpp)
    target_link_libraries(stage194_18_workload_corpus_tests PRIVATE winios_core)
    winios_set_warnings(stage194_18_workload_corpus_tests)
    add_test(NAME stage194_18_workload_corpus_tests COMMAND stage194_18_workload_corpus_tests)
    set_tests_properties(stage194_18_workload_corpus_tests PROPERTIES TIMEOUT 60)

    add_executable(stage195_3_cooperative_switch_tests tests/unit/stage195_3_cooperative_switch_tests.cpp)
    target_link_libraries(stage195_3_cooperative_switch_tests PRIVATE winios_core)
    winios_set_warnings(stage195_3_cooperative_switch_tests)
    add_test(NAME stage195_3_cooperative_switch_tests COMMAND stage195_3_cooperative_switch_tests)
    set_tests_properties(stage195_3_cooperative_switch_tests PROPERTIES TIMEOUT 60)

    add_executable(stage195_4_asynchronous_preemption_tests tests/unit/stage195_4_asynchronous_preemption_tests.cpp)
    target_link_libraries(stage195_4_asynchronous_preemption_tests PRIVATE winios_core)
    winios_set_warnings(stage195_4_asynchronous_preemption_tests)
    add_test(NAME stage195_4_asynchronous_preemption_tests COMMAND stage195_4_asynchronous_preemption_tests)
    set_tests_properties(stage195_4_asynchronous_preemption_tests PROPERTIES TIMEOUT 60)

    add_executable(stage195_10_timer_and_sync_stress_tests tests/unit/stage195_10_timer_and_sync_stress_tests.cpp)
    target_link_libraries(stage195_10_timer_and_sync_stress_tests PRIVATE winios_core)
    winios_set_warnings(stage195_10_timer_and_sync_stress_tests)
    add_test(NAME stage195_10_timer_and_sync_stress_tests COMMAND stage195_10_timer_and_sync_stress_tests)
    set_tests_properties(stage195_10_timer_and_sync_stress_tests PROPERTIES TIMEOUT 60)

    add_executable(stage195_15_demand_paging_concurrency_tests tests/unit/stage195_15_demand_paging_concurrency_tests.cpp)
    target_link_libraries(stage195_15_demand_paging_concurrency_tests PRIVATE winios_core)
    winios_set_warnings(stage195_15_demand_paging_concurrency_tests)
    add_test(NAME stage195_15_demand_paging_concurrency_tests COMMAND stage195_15_demand_paging_concurrency_tests)
    set_tests_properties(stage195_15_demand_paging_concurrency_tests PROPERTIES TIMEOUT 60)

    add_executable(stage195_16_allocator_stress_tests tests/unit/stage195_16_allocator_stress_tests.cpp)
    target_link_libraries(stage195_16_allocator_stress_tests PRIVATE winios_core)
    winios_set_warnings(stage195_16_allocator_stress_tests)
    add_test(NAME stage195_16_allocator_stress_tests COMMAND stage195_16_allocator_stress_tests)
    set_tests_properties(stage195_16_allocator_stress_tests PROPERTIES TIMEOUT 60)

    add_executable(stage195_17_long_running_workload_tests tests/unit/stage195_17_long_running_workload_tests.cpp)
    target_link_libraries(stage195_17_long_running_workload_tests PRIVATE winios_core)
    winios_set_warnings(stage195_17_long_running_workload_tests)
    add_test(NAME stage195_17_long_running_workload_tests COMMAND stage195_17_long_running_workload_tests)
    set_tests_properties(stage195_17_long_running_workload_tests PROPERTIES TIMEOUT 60)

    # Campaign 196: ARM64 Memory Model, Atomic Operations, Kernel Concurrency & SMP Correctness
    add_executable(stage196_2_exclusive_monitor_tests tests/unit/stage196_2_exclusive_monitor_tests.cpp)
    target_link_libraries(stage196_2_exclusive_monitor_tests PRIVATE winios_core)
    winios_set_warnings(stage196_2_exclusive_monitor_tests)
    add_test(NAME stage196_2_exclusive_monitor_tests COMMAND stage196_2_exclusive_monitor_tests)
    set_tests_properties(stage196_2_exclusive_monitor_tests PROPERTIES TIMEOUT 60)

    add_executable(stage196_3_atomic_instructions_tests tests/unit/stage196_3_atomic_instructions_tests.cpp)
    target_link_libraries(stage196_3_atomic_instructions_tests PRIVATE winios_core)
    winios_set_warnings(stage196_3_atomic_instructions_tests)
    add_test(NAME stage196_3_atomic_instructions_tests COMMAND stage196_3_atomic_instructions_tests)
    set_tests_properties(stage196_3_atomic_instructions_tests PROPERTIES TIMEOUT 60)

    add_executable(stage196_4_smp_atomics_tests tests/unit/stage196_4_smp_atomics_tests.cpp)
    target_link_libraries(stage196_4_smp_atomics_tests PRIVATE winios_core)
    winios_set_warnings(stage196_4_smp_atomics_tests)
    add_test(NAME stage196_4_smp_atomics_tests COMMAND stage196_4_smp_atomics_tests)
    set_tests_properties(stage196_4_smp_atomics_tests PROPERTIES TIMEOUT 60)

    add_executable(stage196_5_barrier_tests tests/unit/stage196_5_barrier_tests.cpp)
    target_link_libraries(stage196_5_barrier_tests PRIVATE winios_core)
    winios_set_warnings(stage196_5_barrier_tests)
    add_test(NAME stage196_5_barrier_tests COMMAND stage196_5_barrier_tests)
    set_tests_properties(stage196_5_barrier_tests PROPERTIES TIMEOUT 60)

    add_executable(stage196_6_acquire_release_tests tests/unit/stage196_6_acquire_release_tests.cpp)
    target_link_libraries(stage196_6_acquire_release_tests PRIVATE winios_core)
    winios_set_warnings(stage196_6_acquire_release_tests)
    add_test(NAME stage196_6_acquire_release_tests COMMAND stage196_6_acquire_release_tests)
    set_tests_properties(stage196_6_acquire_release_tests PROPERTIES TIMEOUT 60)

    add_executable(stage196_7_spinlock_stress_tests tests/unit/stage196_7_spinlock_stress_tests.cpp)
    target_link_libraries(stage196_7_spinlock_stress_tests PRIVATE winios_core)
    winios_set_warnings(stage196_7_spinlock_stress_tests)
    add_test(NAME stage196_7_spinlock_stress_tests COMMAND stage196_7_spinlock_stress_tests)
    set_tests_properties(stage196_7_spinlock_stress_tests PROPERTIES TIMEOUT 60)

    add_executable(stage196_9_scheduler_integrity_tests tests/unit/stage196_9_scheduler_integrity_tests.cpp)
    target_link_libraries(stage196_9_scheduler_integrity_tests PRIVATE winios_core)
    winios_set_warnings(stage196_9_scheduler_integrity_tests)
    add_test(NAME stage196_9_scheduler_integrity_tests COMMAND stage196_9_scheduler_integrity_tests)
    set_tests_properties(stage196_9_scheduler_integrity_tests PROPERTIES TIMEOUT 60)

    add_executable(stage196_11_tlb_and_context_tests tests/unit/stage196_11_tlb_and_context_tests.cpp)
    target_link_libraries(stage196_11_tlb_and_context_tests PRIVATE winios_core)
    winios_set_warnings(stage196_11_tlb_and_context_tests)
    add_test(NAME stage196_11_tlb_and_context_tests COMMAND stage196_11_tlb_and_context_tests)
    set_tests_properties(stage196_11_tlb_and_context_tests PROPERTIES TIMEOUT 60)

    add_executable(stage196_13_smp_stress_tests tests/unit/stage196_13_smp_stress_tests.cpp)
    target_link_libraries(stage196_13_smp_stress_tests PRIVATE winios_core)
    winios_set_warnings(stage196_13_smp_stress_tests)
    add_test(NAME stage196_13_smp_stress_tests COMMAND stage196_13_smp_stress_tests)
    set_tests_properties(stage196_13_smp_stress_tests PROPERTIES TIMEOUT 60)

    add_executable(stage196_14_allocator_concurrency_tests tests/unit/stage196_14_allocator_concurrency_tests.cpp)
    target_link_libraries(stage196_14_allocator_concurrency_tests PRIVATE winios_core)
    winios_set_warnings(stage196_14_allocator_concurrency_tests)
    add_test(NAME stage196_14_allocator_concurrency_tests COMMAND stage196_14_allocator_concurrency_tests)
    set_tests_properties(stage196_14_allocator_concurrency_tests PROPERTIES TIMEOUT 60)

    add_executable(stage196_15_ipc_lifetime_tests tests/unit/stage196_15_ipc_lifetime_tests.cpp)
    target_link_libraries(stage196_15_ipc_lifetime_tests PRIVATE winios_core)
    winios_set_warnings(stage196_15_ipc_lifetime_tests)
    add_test(NAME stage196_15_ipc_lifetime_tests COMMAND stage196_15_ipc_lifetime_tests)
    set_tests_properties(stage196_15_ipc_lifetime_tests PROPERTIES TIMEOUT 60)

    add_executable(stage196_16_deterministic_replay_tests tests/unit/stage196_16_deterministic_replay_tests.cpp)
    target_link_libraries(stage196_16_deterministic_replay_tests PRIVATE winios_core)
    winios_set_warnings(stage196_16_deterministic_replay_tests)
    add_test(NAME stage196_16_deterministic_replay_tests COMMAND stage196_16_deterministic_replay_tests)
    set_tests_properties(stage196_16_deterministic_replay_tests PROPERTIES TIMEOUT 60)

    add_executable(stage196_18_integrated_concurrency_tests tests/unit/stage196_18_integrated_concurrency_tests.cpp)
    target_link_libraries(stage196_18_integrated_concurrency_tests PRIVATE winios_core)
    winios_set_warnings(stage196_18_integrated_concurrency_tests)
    add_test(NAME stage196_18_integrated_concurrency_tests COMMAND stage196_18_integrated_concurrency_tests)
    set_tests_properties(stage196_18_integrated_concurrency_tests PROPERTIES TIMEOUT 60)

    # Campaign 197: ARM64 Memory Model Fidelity, Atomic Instruction Correctness, Weak-Memory Simulation & SMP Conformance
    add_executable(stage197_2_guest_memory_order_tests tests/unit/stage197_2_guest_memory_order_tests.cpp)
    target_link_libraries(stage197_2_guest_memory_order_tests PRIVATE winios_core)
    winios_set_warnings(stage197_2_guest_memory_order_tests)
    add_test(NAME stage197_2_guest_memory_order_tests COMMAND stage197_2_guest_memory_order_tests)
    set_tests_properties(stage197_2_guest_memory_order_tests PROPERTIES TIMEOUT 60)

    add_executable(stage197_3_barrier_semantics_tests tests/unit/stage197_3_barrier_semantics_tests.cpp)
    target_link_libraries(stage197_3_barrier_semantics_tests PRIVATE winios_core)
    winios_set_warnings(stage197_3_barrier_semantics_tests)
    add_test(NAME stage197_3_barrier_semantics_tests COMMAND stage197_3_barrier_semantics_tests)
    set_tests_properties(stage197_3_barrier_semantics_tests PROPERTIES TIMEOUT 60)

    add_executable(stage197_6_exclusive_monitor_tests tests/unit/stage197_6_exclusive_monitor_tests.cpp)
    target_link_libraries(stage197_6_exclusive_monitor_tests PRIVATE winios_core)
    winios_set_warnings(stage197_6_exclusive_monitor_tests)
    add_test(NAME stage197_6_exclusive_monitor_tests COMMAND stage197_6_exclusive_monitor_tests)
    set_tests_properties(stage197_6_exclusive_monitor_tests PROPERTIES TIMEOUT 60)

    add_executable(stage197_7_lse_matrix_tests tests/unit/stage197_7_lse_matrix_tests.cpp)
    target_link_libraries(stage197_7_lse_matrix_tests PRIVATE winios_core)
    winios_set_warnings(stage197_7_lse_matrix_tests)
    add_test(NAME stage197_7_lse_matrix_tests COMMAND stage197_7_lse_matrix_tests)
    set_tests_properties(stage197_7_lse_matrix_tests PROPERTIES TIMEOUT 60)

    add_executable(stage197_8_atomic_fault_tests tests/unit/stage197_8_atomic_fault_tests.cpp)
    target_link_libraries(stage197_8_atomic_fault_tests PRIVATE winios_core)
    winios_set_warnings(stage197_8_atomic_fault_tests)
    add_test(NAME stage197_8_atomic_fault_tests COMMAND stage197_8_atomic_fault_tests)
    set_tests_properties(stage197_8_atomic_fault_tests PROPERTIES TIMEOUT 60)

    add_executable(stage197_10_litmus_tests tests/unit/stage197_10_litmus_tests.cpp)
    target_link_libraries(stage197_10_litmus_tests PRIVATE winios_core)
    winios_set_warnings(stage197_10_litmus_tests)
    add_test(NAME stage197_10_litmus_tests COMMAND stage197_10_litmus_tests)
    set_tests_properties(stage197_10_litmus_tests PROPERTIES TIMEOUT 60)

    add_executable(stage197_12_host_synchronization_isolation_tests tests/unit/stage197_12_host_synchronization_isolation_tests.cpp)
    target_link_libraries(stage197_12_host_synchronization_isolation_tests PRIVATE winios_core)
    winios_set_warnings(stage197_12_host_synchronization_isolation_tests)
    add_test(NAME stage197_12_host_synchronization_isolation_tests COMMAND stage197_12_host_synchronization_isolation_tests)
    set_tests_properties(stage197_12_host_synchronization_isolation_tests PROPERTIES TIMEOUT 60)

    add_executable(stage197_13_deterministic_replay_tests tests/unit/stage197_13_deterministic_replay_tests.cpp)
    target_link_libraries(stage197_13_deterministic_replay_tests PRIVATE winios_core)
    winios_set_warnings(stage197_13_deterministic_replay_tests)
    add_test(NAME stage197_13_deterministic_replay_tests COMMAND stage197_13_deterministic_replay_tests)
    set_tests_properties(stage197_13_deterministic_replay_tests PROPERTIES TIMEOUT 60)

    add_executable(stage197_14_tlbi_page_reuse_tests tests/unit/stage197_14_tlbi_page_reuse_tests.cpp)
    target_link_libraries(stage197_14_tlbi_page_reuse_tests PRIVATE winios_core)
    winios_set_warnings(stage197_14_tlbi_page_reuse_tests)
    add_test(NAME stage197_14_tlbi_page_reuse_tests COMMAND stage197_14_tlbi_page_reuse_tests)
    set_tests_properties(stage197_14_tlbi_page_reuse_tests PROPERTIES TIMEOUT 60)

    add_executable(stage197_15_interrupt_atomic_tests tests/unit/stage197_15_interrupt_atomic_tests.cpp)
    target_link_libraries(stage197_15_interrupt_atomic_tests PRIVATE winios_core)
    winios_set_warnings(stage197_15_interrupt_atomic_tests)
    add_test(NAME stage197_15_interrupt_atomic_tests COMMAND stage197_15_interrupt_atomic_tests)
    set_tests_properties(stage197_15_interrupt_atomic_tests PROPERTIES TIMEOUT 60)

    add_executable(stage197_16_workload_corpus_tests tests/unit/stage197_16_workload_corpus_tests.cpp)
    target_link_libraries(stage197_16_workload_corpus_tests PRIVATE winios_core)
    winios_set_warnings(stage197_16_workload_corpus_tests)
    add_test(NAME stage197_16_workload_corpus_tests COMMAND stage197_16_workload_corpus_tests)
    set_tests_properties(stage197_16_workload_corpus_tests PROPERTIES TIMEOUT 60)

    add_executable(stage197_18_integrated_smp_conformance_tests tests/unit/stage197_18_integrated_smp_conformance_tests.cpp)
    target_link_libraries(stage197_18_integrated_smp_conformance_tests PRIVATE winios_core)
    winios_set_warnings(stage197_18_integrated_smp_conformance_tests)
    add_test(NAME stage197_18_integrated_smp_conformance_tests COMMAND stage197_18_integrated_smp_conformance_tests)
    set_tests_properties(stage197_18_integrated_smp_conformance_tests PROPERTIES TIMEOUT 60)

    add_executable(stage53_manifest_tests tests/unit/stage53_manifest_tests.cpp)
    target_link_libraries(stage53_manifest_tests PRIVATE winios_core)
    winios_set_warnings(stage53_manifest_tests)
    add_test(NAME elf_manifest_tests COMMAND stage53_manifest_tests)
    add_test(NAME elf_session_cli_tests COMMAND ${CMAKE_COMMAND}
        "-DAPP=$<TARGET_FILE:win_ios>" "-DFIXTURES=$<TARGET_FILE:stage49_elf_fixtures>"
        "-DTEST_ROOT=${CMAKE_CURRENT_BINARY_DIR}/Testing/stage53/$<CONFIG>"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/integration/stage53_cli_tests.cmake")
    set_tests_properties(elf_manifest_tests elf_session_cli_tests PROPERTIES TIMEOUT 120)

    add_executable(stage49_elf_fixtures tests/support/stage49_elf_fixtures.cpp)
    winios_set_warnings(stage49_elf_fixtures)
    foreach(suite success failures arguments)
        add_test(NAME elf_cli_${suite}_tests COMMAND ${CMAKE_COMMAND}
            "-DAPP=$<TARGET_FILE:win_ios>"
            "-DFIXTURES=$<TARGET_FILE:stage49_elf_fixtures>"
            "-DTEST_DIR=${CMAKE_CURRENT_BINARY_DIR}/Testing/elf_cli/$<CONFIG>/${suite}"
            "-DSUITE=${suite}"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/integration/stage49_elf_cli_tests.cmake")
        set_tests_properties(elf_cli_${suite}_tests PROPERTIES TIMEOUT 60)
    endforeach()

    add_executable(threading_tests
        tests/unit/threading_tests.cpp
    )
    target_link_libraries(threading_tests PRIVATE winios_core)
    winios_set_warnings(threading_tests)
    add_test(NAME threading_tests COMMAND threading_tests)

    add_executable(memory_ordering_tests
        tests/unit/memory_ordering_tests.cpp
    )
    target_link_libraries(memory_ordering_tests PRIVATE winios_core)
    winios_set_warnings(memory_ordering_tests)
    add_test(NAME memory_ordering_tests COMMAND memory_ordering_tests)

    add_executable(advanced_mmu_tests
        tests/unit/advanced_mmu_tests.cpp
    )
    target_link_libraries(advanced_mmu_tests PRIVATE winios_core)
    winios_set_warnings(advanced_mmu_tests)
    add_test(NAME advanced_mmu_tests COMMAND advanced_mmu_tests)

    add_executable(gicv3_tests
        tests/unit/gicv3_tests.cpp
    )
    target_link_libraries(gicv3_tests PRIVATE winios_core)
    winios_set_warnings(gicv3_tests)
    add_test(NAME gicv3_tests COMMAND gicv3_tests)

    add_executable(el3_tests
        tests/unit/el3_tests.cpp
    )
    target_link_libraries(el3_tests PRIVATE winios_core)
    winios_set_warnings(el3_tests)
    add_test(NAME el3_tests COMMAND el3_tests)

    add_executable(psci_tests
        tests/unit/psci_tests.cpp
    )
    target_link_libraries(psci_tests PRIVATE winios_core)
    winios_set_warnings(psci_tests)
    add_test(NAME psci_tests COMMAND psci_tests)

    add_executable(pmu_tests
        tests/unit/pmu_tests.cpp
    )
    target_link_libraries(pmu_tests PRIVATE winios_core)
    winios_set_warnings(pmu_tests)
    add_test(NAME pmu_tests COMMAND pmu_tests)

    add_executable(pmu_reference_tests
        tests/unit/pmu_reference_tests.cpp
    )
    target_link_libraries(pmu_reference_tests PRIVATE winios_core)
    winios_set_warnings(pmu_reference_tests)
    add_test(NAME pmu_reference_tests COMMAND pmu_reference_tests)

    add_executable(pmu_recording_replay_tests
        tests/unit/pmu_recording_replay_tests.cpp
    )
    target_link_libraries(pmu_recording_replay_tests PRIVATE winios_core)
    winios_set_warnings(pmu_recording_replay_tests)
    add_test(NAME pmu_recording_replay_tests COMMAND pmu_recording_replay_tests)

    add_executable(pmu_benchmarks
        tests/unit/pmu_benchmarks.cpp
    )
    target_link_libraries(pmu_benchmarks PRIVATE winios_core)
    winios_set_warnings(pmu_benchmarks)

    add_executable(timer_tests
        tests/unit/timer_tests.cpp
    )
    target_link_libraries(timer_tests PRIVATE winios_core)
    winios_set_warnings(timer_tests)
    add_test(NAME timer_tests COMMAND timer_tests)

    add_executable(stage41_timer_tests
        tests/unit/stage41_timer_tests.cpp
    )
    target_link_libraries(stage41_timer_tests PRIVATE winios_core)
    winios_set_warnings(stage41_timer_tests)
    add_test(NAME generic_timer_register_tests COMMAND stage41_timer_tests)
    add_test(NAME physical_timer_tests COMMAND stage41_timer_tests)
    add_test(NAME virtual_timer_tests COMMAND stage41_timer_tests)
    add_test(NAME timer_privilege_tests COMMAND stage41_timer_tests)
    add_test(NAME timer_gic_integration_tests COMMAND stage41_timer_tests)
    add_test(NAME timer_smp_isolation_tests COMMAND stage41_timer_tests)
    add_test(NAME timer_snapshot_replay_tests COMMAND stage41_timer_tests)
    add_test(NAME timer_reference_tests COMMAND stage41_timer_tests)

    add_executable(generic_timer_benchmarks
        tests/unit/generic_timer_benchmarks.cpp
    )
    target_link_libraries(generic_timer_benchmarks PRIVATE winios_core)
    winios_set_warnings(generic_timer_benchmarks)

    add_executable(stage42_fp_simd_tests
        tests/unit/stage42_fp_simd_tests.cpp
    )
    target_link_libraries(stage42_fp_simd_tests PRIVATE winios_core)
    winios_set_warnings(stage42_fp_simd_tests)
    add_test(NAME fp_simd_register_tests COMMAND stage42_fp_simd_tests)
    add_test(NAME fpcr_fpsr_tests COMMAND stage42_fp_simd_tests)
    add_test(NAME scalar_fp_execution_tests COMMAND stage42_fp_simd_tests)
    add_test(NAME advanced_simd_execution_tests COMMAND stage42_fp_simd_tests)
    add_test(NAME fp_simd_trap_tests COMMAND stage42_fp_simd_tests)
    add_test(NAME fp_simd_smp_tests COMMAND stage42_fp_simd_tests)
    add_test(NAME fp_simd_snapshot_replay_tests COMMAND stage42_fp_simd_tests)
    add_test(NAME fp_simd_reference_tests COMMAND stage42_fp_simd_tests)

    add_executable(stage43_exclusive_tests
        tests/unit/stage43_exclusive_tests.cpp
    )
    target_link_libraries(stage43_exclusive_tests PRIVATE winios_core)
    winios_set_warnings(stage43_exclusive_tests)
    add_test(NAME exclusive_load_store_tests COMMAND stage43_exclusive_tests)
    add_test(NAME exclusive_monitor_tests COMMAND stage43_exclusive_tests)
    add_test(NAME exclusive_pair_tests COMMAND stage43_exclusive_tests)
    add_test(NAME clrex_tests COMMAND stage43_exclusive_tests)
    add_test(NAME acquire_release_tests COMMAND stage43_exclusive_tests)
    add_test(NAME exclusive_smp_tests COMMAND stage43_exclusive_tests)
    add_test(NAME exclusive_snapshot_replay_tests COMMAND stage43_exclusive_tests)
    add_test(NAME exclusive_reference_tests COMMAND stage43_exclusive_tests)

    add_executable(stage44_lse_tests
        tests/unit/stage44_lse_tests.cpp
    )
    target_link_libraries(stage44_lse_tests PRIVATE winios_core)
    winios_set_warnings(stage44_lse_tests)
    add_test(NAME lse_cas_tests COMMAND stage44_lse_tests)
    add_test(NAME lse_swap_tests COMMAND stage44_lse_tests)
    add_test(NAME lse_atomic_arithmetic_tests COMMAND stage44_lse_tests)
    add_test(NAME lse_atomic_logical_tests COMMAND stage44_lse_tests)
    add_test(NAME lse_acquire_release_tests COMMAND stage44_lse_tests)
    add_test(NAME lse_smp_tests COMMAND stage44_lse_tests)
    add_test(NAME lse_memory_fault_tests COMMAND stage44_lse_tests)
    add_test(NAME lse_snapshot_replay_tests COMMAND stage44_lse_tests)
    add_test(NAME lse_reference_tests COMMAND stage44_lse_tests)

    add_executable(stage45_cache_tests
        tests/unit/stage45_cache_tests.cpp
    )
    target_link_libraries(stage45_cache_tests PRIVATE winios_core)
    winios_set_warnings(stage45_cache_tests)
    add_test(NAME cache_register_tests COMMAND stage45_cache_tests)
    add_test(NAME dc_zva_tests COMMAND stage45_cache_tests)
    add_test(NAME dc_maintenance_tests COMMAND stage45_cache_tests)
    add_test(NAME ic_maintenance_tests COMMAND stage45_cache_tests)
    add_test(NAME cache_barrier_tests COMMAND stage45_cache_tests)
    add_test(NAME self_modifying_code_tests COMMAND stage45_cache_tests)
    add_test(NAME cache_smp_dma_tests COMMAND stage45_cache_tests)
    add_test(NAME cache_snapshot_replay_tests COMMAND stage45_cache_tests)
    add_test(NAME cache_reference_tests COMMAND stage45_cache_tests)

    add_executable(debug_architecture_tests
        tests/unit/debug_architecture_tests.cpp
    )
    target_link_libraries(debug_architecture_tests PRIVATE winios_core)
    winios_set_warnings(debug_architecture_tests)
    add_test(NAME debug_architecture_tests COMMAND debug_architecture_tests)

    add_executable(debug_sysreg_tests
        tests/unit/debug_sysreg_tests.cpp
    )
    target_link_libraries(debug_sysreg_tests PRIVATE winios_core)
    winios_set_warnings(debug_sysreg_tests)
    add_test(NAME debug_sysreg_tests COMMAND debug_sysreg_tests)

    add_executable(breakpoint_tests
        tests/unit/breakpoint_tests.cpp
    )
    target_link_libraries(breakpoint_tests PRIVATE winios_core)
    winios_set_warnings(breakpoint_tests)
    add_test(NAME breakpoint_tests COMMAND breakpoint_tests)

    add_executable(watchpoint_tests
        tests/unit/watchpoint_tests.cpp
    )
    target_link_libraries(watchpoint_tests PRIVATE winios_core)
    winios_set_warnings(watchpoint_tests)
    add_test(NAME watchpoint_tests COMMAND watchpoint_tests)

    add_executable(debug_exception_tests
        tests/unit/debug_exception_tests.cpp
    )
    target_link_libraries(debug_exception_tests PRIVATE winios_core)
    winios_set_warnings(debug_exception_tests)
    add_test(NAME debug_exception_tests COMMAND debug_exception_tests)

    add_executable(linked_debug_tests
        tests/unit/linked_debug_tests.cpp
    )
    target_link_libraries(linked_debug_tests PRIVATE winios_core)
    winios_set_warnings(linked_debug_tests)
    add_test(NAME linked_debug_tests COMMAND linked_debug_tests)

    add_executable(single_step_tests
        tests/unit/single_step_tests.cpp
    )
    target_link_libraries(single_step_tests PRIVATE winios_core)
    winios_set_warnings(single_step_tests)
    add_test(NAME single_step_tests COMMAND single_step_tests)

    add_executable(debug_integration_tests
        tests/unit/debug_integration_tests.cpp
    )
    target_link_libraries(debug_integration_tests PRIVATE winios_core)
    winios_set_warnings(debug_integration_tests)
    add_test(NAME debug_integration_tests COMMAND debug_integration_tests)

    add_executable(trace_schema_tests
        tests/unit/trace_schema_tests.cpp
    )
    target_link_libraries(trace_schema_tests PRIVATE winios_core)
    winios_set_warnings(trace_schema_tests)
    add_test(NAME trace_schema_tests COMMAND trace_schema_tests)

    add_executable(trace_ring_buffer_tests
        tests/unit/trace_ring_buffer_tests.cpp
    )
    target_link_libraries(trace_ring_buffer_tests PRIVATE winios_core)
    winios_set_warnings(trace_ring_buffer_tests)
    add_test(NAME trace_ring_buffer_tests COMMAND trace_ring_buffer_tests)

    add_executable(trace_ring_buffer_benchmark
        tools/trace_ring_buffer_benchmark.cpp
    )
    target_link_libraries(trace_ring_buffer_benchmark PRIVATE winios_core)
    winios_set_warnings(trace_ring_buffer_benchmark)

    add_executable(trace_serializer_tests
        tests/unit/trace_serializer_tests.cpp
    )
    target_link_libraries(trace_serializer_tests PRIVATE winios_core)
    winios_set_warnings(trace_serializer_tests)
    add_test(NAME trace_serializer_tests COMMAND trace_serializer_tests)

    add_executable(trace_file_writer_tests
        tests/unit/trace_file_writer_tests.cpp
    )
    target_link_libraries(trace_file_writer_tests PRIVATE winios_core)
    winios_set_warnings(trace_file_writer_tests)
    add_test(NAME trace_file_writer_tests COMMAND trace_file_writer_tests)

    add_executable(trace_file_reader_tests
        tests/unit/trace_file_reader_tests.cpp
    )
    target_link_libraries(trace_file_reader_tests PRIVATE winios_core)
    winios_set_warnings(trace_file_reader_tests)
    add_test(NAME trace_file_reader_tests COMMAND trace_file_reader_tests)

    add_executable(trace_file_sink_benchmark
        tools/trace_file_sink_benchmark.cpp
    )
    target_link_libraries(trace_file_sink_benchmark PRIVATE winios_core)
    winios_set_warnings(trace_file_sink_benchmark)

    add_executable(trace_config_tests
        tests/unit/trace_config_tests.cpp
    )
    target_link_libraries(trace_config_tests PRIVATE winios_core)
    winios_set_warnings(trace_config_tests)
    add_test(NAME trace_config_tests COMMAND trace_config_tests)

    add_executable(trace_manager_tests
        tests/unit/trace_manager_tests.cpp
    )
    target_link_libraries(trace_manager_tests PRIVATE winios_core)
    winios_set_warnings(trace_manager_tests)
    add_test(NAME trace_manager_tests COMMAND trace_manager_tests)

    add_executable(trace_pipeline_tests
        tests/integration/trace_pipeline_tests.cpp
    )
    target_link_libraries(trace_pipeline_tests PRIVATE winios_core)
    winios_set_warnings(trace_pipeline_tests)
    add_test(NAME trace_pipeline_tests COMMAND trace_pipeline_tests)

    add_executable(trace_manager_benchmark
        tools/trace_manager_benchmark.cpp
    )
    target_link_libraries(trace_manager_benchmark PRIVATE winios_core)
    winios_set_warnings(trace_manager_benchmark)

    add_executable(cpu_trace_tests
        tests/unit/cpu_trace_tests.cpp
    )
    target_link_libraries(cpu_trace_tests PRIVATE winios_core)
    winios_set_warnings(cpu_trace_tests)
    add_test(NAME cpu_trace_tests COMMAND cpu_trace_tests)

    add_executable(cpu_trace_pipeline_tests
        tests/integration/cpu_trace_pipeline_tests.cpp
    )
    target_link_libraries(cpu_trace_pipeline_tests PRIVATE winios_core)
    winios_set_warnings(cpu_trace_pipeline_tests)
    add_test(NAME cpu_trace_pipeline_tests COMMAND cpu_trace_pipeline_tests)

    add_executable(branch_trace_tests
        tests/unit/branch_trace_tests.cpp
    )
    target_link_libraries(branch_trace_tests PRIVATE winios_core)
    winios_set_warnings(branch_trace_tests)
    add_test(NAME branch_trace_tests COMMAND branch_trace_tests)

    add_executable(branch_trace_pipeline_tests
        tests/integration/branch_trace_pipeline_tests.cpp
    )
    target_link_libraries(branch_trace_pipeline_tests PRIVATE winios_core)
    winios_set_warnings(branch_trace_pipeline_tests)
    add_test(NAME branch_trace_pipeline_tests COMMAND branch_trace_pipeline_tests)

    add_executable(exception_trace_tests
        tests/unit/exception_trace_tests.cpp
    )
    target_link_libraries(exception_trace_tests PRIVATE winios_core)
    winios_set_warnings(exception_trace_tests)
    add_test(NAME exception_trace_tests COMMAND exception_trace_tests)

    add_executable(exception_trace_pipeline_tests
        tests/integration/exception_trace_pipeline_tests.cpp
    )
    target_link_libraries(exception_trace_pipeline_tests PRIVATE winios_core)
    winios_set_warnings(exception_trace_pipeline_tests)
    add_test(NAME exception_trace_pipeline_tests COMMAND exception_trace_pipeline_tests)

    add_executable(sysreg_trace_tests
        tests/unit/sysreg_trace_tests.cpp
    )
    target_link_libraries(sysreg_trace_tests PRIVATE winios_core)
    winios_set_warnings(sysreg_trace_tests)
    add_test(NAME sysreg_trace_tests COMMAND sysreg_trace_tests)

    add_executable(sysreg_trace_pipeline_tests
        tests/integration/sysreg_trace_pipeline_tests.cpp
    )
    target_link_libraries(sysreg_trace_pipeline_tests PRIVATE winios_core)
    winios_set_warnings(sysreg_trace_pipeline_tests)
    add_test(NAME sysreg_trace_pipeline_tests COMMAND sysreg_trace_pipeline_tests)

    add_executable(memory_trace_tests
        tests/unit/memory_trace_tests.cpp
    )
    target_link_libraries(memory_trace_tests PRIVATE winios_core)
    winios_set_warnings(memory_trace_tests)
    add_test(NAME memory_trace_tests COMMAND memory_trace_tests)

    add_executable(memory_trace_pipeline_tests
        tests/integration/memory_trace_pipeline_tests.cpp
    )
    target_link_libraries(memory_trace_pipeline_tests PRIVATE winios_core)
    winios_set_warnings(memory_trace_pipeline_tests)
    add_test(NAME memory_trace_pipeline_tests COMMAND memory_trace_pipeline_tests)

    add_executable(debug_trace_tests
        tests/unit/debug_trace_tests.cpp
    )
    target_link_libraries(debug_trace_tests PRIVATE winios_core)
    winios_set_warnings(debug_trace_tests)
    add_test(NAME debug_trace_tests COMMAND debug_trace_tests)

    add_executable(debug_trace_pipeline_tests
        tests/integration/debug_trace_pipeline_tests.cpp
    )
    target_link_libraries(debug_trace_pipeline_tests PRIVATE winios_core)
    winios_set_warnings(debug_trace_pipeline_tests)
    add_test(NAME debug_trace_pipeline_tests COMMAND debug_trace_pipeline_tests)

    add_executable(interrupt_trace_tests
        tests/unit/interrupt_trace_tests.cpp
    )
    target_link_libraries(interrupt_trace_tests PRIVATE winios_core)
    winios_set_warnings(interrupt_trace_tests)
    add_test(NAME interrupt_trace_tests COMMAND interrupt_trace_tests)

    add_executable(interrupt_trace_pipeline_tests
        tests/integration/interrupt_trace_pipeline_tests.cpp
    )
    target_link_libraries(interrupt_trace_pipeline_tests PRIVATE winios_core)
    winios_set_warnings(interrupt_trace_pipeline_tests)
    add_test(NAME interrupt_trace_pipeline_tests COMMAND interrupt_trace_pipeline_tests)

    add_executable(cpu_lifecycle_trace_tests
        tests/unit/cpu_lifecycle_trace_tests.cpp
    )
    target_link_libraries(cpu_lifecycle_trace_tests PRIVATE winios_core)
    winios_set_warnings(cpu_lifecycle_trace_tests)
    add_test(NAME cpu_lifecycle_trace_tests COMMAND cpu_lifecycle_trace_tests)

    add_executable(context_change_trace_tests
        tests/unit/context_change_trace_tests.cpp
    )
    target_link_libraries(context_change_trace_tests PRIVATE winios_core)
    winios_set_warnings(context_change_trace_tests)
    add_test(NAME context_change_trace_tests COMMAND context_change_trace_tests)

    add_executable(lifecycle_trace_pipeline_tests
        tests/integration/lifecycle_trace_pipeline_tests.cpp
    )
    target_link_libraries(lifecycle_trace_pipeline_tests PRIVATE winios_core)
    winios_set_warnings(lifecycle_trace_pipeline_tests)
    add_test(NAME lifecycle_trace_pipeline_tests COMMAND lifecycle_trace_pipeline_tests)

    add_executable(timer_trace_tests
        tests/unit/timer_trace_tests.cpp
    )
    target_link_libraries(timer_trace_tests PRIVATE winios_core)
    winios_set_warnings(timer_trace_tests)
    add_test(NAME timer_trace_tests COMMAND timer_trace_tests)

    add_executable(timer_trace_pipeline_tests
        tests/integration/timer_trace_pipeline_tests.cpp
    )
    target_link_libraries(timer_trace_pipeline_tests PRIVATE winios_core)
    winios_set_warnings(timer_trace_pipeline_tests)
    add_test(NAME timer_trace_pipeline_tests COMMAND timer_trace_pipeline_tests)

    add_executable(trace_analyzer_tests
        tests/unit/trace_analyzer_tests.cpp
    )
    target_link_libraries(trace_analyzer_tests PRIVATE winios_core)
    winios_set_warnings(trace_analyzer_tests)
    add_test(NAME trace_analyzer_tests COMMAND trace_analyzer_tests)

    add_executable(trace_analysis_pipeline_tests
        tests/integration/trace_analysis_pipeline_tests.cpp
    )
    target_link_libraries(trace_analysis_pipeline_tests PRIVATE winios_core)
    winios_set_warnings(trace_analysis_pipeline_tests)
    add_test(NAME trace_analysis_pipeline_tests COMMAND trace_analysis_pipeline_tests)

    add_executable(cpu_trace_benchmark
        tools/cpu_trace_benchmark.cpp
    )
    target_link_libraries(cpu_trace_benchmark PRIVATE winios_core)
    winios_set_warnings(cpu_trace_benchmark)

    add_executable(trace_analysis_benchmark
        tools/trace_analysis_benchmark.cpp
    )
    target_link_libraries(trace_analysis_benchmark PRIVATE winios_core)
    winios_set_warnings(trace_analysis_benchmark)

    add_executable(concurrency_benchmark
        tools/concurrency_benchmark.cpp
    )
    target_link_libraries(concurrency_benchmark PRIVATE winios_core)
    winios_set_warnings(concurrency_benchmark)

    add_executable(debug_benchmark
        tools/debug_benchmark.cpp
    )
    target_link_libraries(debug_benchmark PRIVATE winios_core)
    winios_set_warnings(debug_benchmark)

    # Deterministic child process used only by inferno_launcher_tests. It is a
    # fixture, not a test: the launcher's process handling must be covered even
    # when no local Inferno build exists.
    add_executable(launcher_test_child
        tests/support/launcher_test_child.cpp
    )
    winios_set_warnings(launcher_test_child)

    add_executable(inferno_launcher_tests
        tests/unit/inferno_launcher_tests.cpp
    )
    target_link_libraries(inferno_launcher_tests PRIVATE winios_core)
    winios_set_warnings(inferno_launcher_tests)
    target_compile_definitions(inferno_launcher_tests PRIVATE
        WINIOS_TEST_CHILD_EXE="$<TARGET_FILE:launcher_test_child>")
    add_dependencies(inferno_launcher_tests launcher_test_child)
    add_test(NAME inferno_launcher_tests COMMAND inferno_launcher_tests)

    # Opt-in integration checks against a separately built ChefKiss Inferno.
    # Returns 77 (CTest SKIP_RETURN_CODE) when no local build is configured, so
    # the default test run stays independent of an Inferno checkout.
    add_executable(snapshot_tests
        tests/unit/snapshot_tests.cpp
    )
    target_link_libraries(snapshot_tests PRIVATE winios_core)
    winios_set_warnings(snapshot_tests)
    add_test(NAME snapshot_tests COMMAND snapshot_tests)

    add_executable(snapshot_benchmark
        tests/unit/snapshot_benchmark.cpp
    )
    target_link_libraries(snapshot_benchmark PRIVATE winios_core)
    winios_set_warnings(snapshot_benchmark)

    add_executable(sndl_tests
        tests/unit/sndl_tests.cpp
    )
    target_link_libraries(sndl_tests PRIVATE winios_core)
    winios_set_warnings(sndl_tests)
    add_test(NAME sndl_tests COMMAND sndl_tests)

    add_executable(sndl_benchmark
        tests/unit/sndl_benchmark.cpp
    )
    target_link_libraries(sndl_benchmark PRIVATE winios_core)
    winios_set_warnings(sndl_benchmark)

    add_executable(replay_tests
        tests/unit/replay_tests.cpp
    )
    target_link_libraries(replay_tests PRIVATE winios_core)
    winios_set_warnings(replay_tests)
    add_test(NAME replay_tests COMMAND replay_tests)

    add_executable(replay_benchmark
        tests/unit/replay_benchmark.cpp
    )
    target_link_libraries(replay_benchmark PRIVATE winios_core)
    winios_set_warnings(replay_benchmark)

    add_executable(replay_hardening_tests
        tests/unit/replay_hardening_tests.cpp
    )
    target_link_libraries(replay_hardening_tests PRIVATE winios_core)
    winios_set_warnings(replay_hardening_tests)
    add_test(NAME replay_hardening_tests COMMAND replay_hardening_tests)

    add_executable(replay_hardening_benchmark
        tests/unit/replay_hardening_benchmark.cpp
    )
    target_link_libraries(replay_hardening_benchmark PRIVATE winios_core)
    winios_set_warnings(replay_hardening_benchmark)

    add_executable(replay_scalability_tests
        tests/unit/replay_scalability_tests.cpp
    )
    target_link_libraries(replay_scalability_tests PRIVATE winios_core)
    winios_set_warnings(replay_scalability_tests)
    add_test(NAME replay_scalability_tests COMMAND replay_scalability_tests)

    add_executable(replay_scalability_benchmark
        tests/unit/replay_scalability_benchmark.cpp
    )
    target_link_libraries(replay_scalability_benchmark PRIVATE winios_core)
    winios_set_warnings(replay_scalability_benchmark)

    add_executable(smp_foundation_tests
        tests/unit/smp_foundation_tests.cpp
    )
    target_link_libraries(smp_foundation_tests PRIVATE winios_core)
    winios_set_warnings(smp_foundation_tests)
    add_test(NAME smp_foundation_tests COMMAND smp_foundation_tests)

    add_executable(smp_foundation_benchmark
        tests/unit/smp_foundation_benchmark.cpp
    )
    target_link_libraries(smp_foundation_benchmark PRIVATE winios_core)
    winios_set_warnings(smp_foundation_benchmark)

    add_executable(smp_snapshot_tests
        tests/unit/smp_snapshot_tests.cpp
    )
    target_link_libraries(smp_snapshot_tests PRIVATE winios_core)
    winios_set_warnings(smp_snapshot_tests)
    add_test(NAME smp_snapshot_tests COMMAND smp_snapshot_tests)

    add_executable(smp_snapshot_benchmark
        tests/unit/smp_snapshot_benchmark.cpp
    )
    target_link_libraries(smp_snapshot_benchmark PRIVATE winios_core)
    winios_set_warnings(smp_snapshot_benchmark)

    add_executable(smp_sndl_v2_tests
        tests/unit/smp_sndl_v2_tests.cpp
    )
    target_link_libraries(smp_sndl_v2_tests PRIVATE winios_core)
    winios_set_warnings(smp_sndl_v2_tests)
    add_test(NAME smp_sndl_v2_tests COMMAND smp_sndl_v2_tests)

    add_executable(smp_sndl_v2_benchmark
        tests/unit/smp_sndl_v2_benchmark.cpp
    )
    target_link_libraries(smp_sndl_v2_benchmark PRIVATE winios_core)
    winios_set_warnings(smp_sndl_v2_benchmark)

    add_executable(sndl_v2_hardening_tests
        tests/unit/sndl_v2_hardening_tests.cpp
    )
    target_link_libraries(sndl_v2_hardening_tests PRIVATE winios_core)
    winios_set_warnings(sndl_v2_hardening_tests)
    add_test(NAME sndl_v2_hardening_tests COMMAND sndl_v2_hardening_tests)

    add_executable(sndl_v2_hardening_benchmark
        tests/unit/sndl_v2_hardening_benchmark.cpp
    )
    target_link_libraries(sndl_v2_hardening_benchmark PRIVATE winios_core)
    winios_set_warnings(sndl_v2_hardening_benchmark)

    add_executable(smp_replay_tests
        tests/unit/smp_replay_tests.cpp
    )
    target_link_libraries(smp_replay_tests PRIVATE winios_core)
    winios_set_warnings(smp_replay_tests)
    add_test(NAME smp_replay_tests COMMAND smp_replay_tests)

    add_executable(smp_replay_benchmark
        tests/unit/smp_replay_benchmark.cpp
    )
    target_link_libraries(smp_replay_benchmark PRIVATE winios_core)
    winios_set_warnings(smp_replay_benchmark)

    add_executable(smp_four_core_replay_tests
        tests/unit/smp_four_core_replay_tests.cpp
    )
    target_link_libraries(smp_four_core_replay_tests PRIVATE winios_core)
    winios_set_warnings(smp_four_core_replay_tests)
    add_test(NAME smp_four_core_replay_tests COMMAND smp_four_core_replay_tests)

    add_executable(smp_four_core_replay_benchmark
        tests/unit/smp_four_core_replay_benchmark.cpp
    )
    target_link_libraries(smp_four_core_replay_benchmark PRIVATE winios_core)
    winios_set_warnings(smp_four_core_replay_benchmark)

    add_executable(smp_topology_scalability_tests
        tests/unit/smp_topology_scalability_tests.cpp
    )
    target_link_libraries(smp_topology_scalability_tests PRIVATE winios_core)
    winios_set_warnings(smp_topology_scalability_tests)
    add_test(NAME smp_topology_scalability_tests COMMAND smp_topology_scalability_tests)

    add_executable(smp_eight_core_architecture_tests
        tests/unit/smp_eight_core_architecture_tests.cpp
    )
    target_link_libraries(smp_eight_core_architecture_tests PRIVATE winios_core)
    winios_set_warnings(smp_eight_core_architecture_tests)
    add_test(NAME smp_eight_core_architecture_tests COMMAND smp_eight_core_architecture_tests)

    add_executable(smp_eight_core_replay_tests
        tests/unit/smp_eight_core_replay_tests.cpp
    )
    target_link_libraries(smp_eight_core_replay_tests PRIVATE winios_core)
    winios_set_warnings(smp_eight_core_replay_tests)
    add_test(NAME smp_eight_core_replay_tests COMMAND smp_eight_core_replay_tests)

    add_executable(smp_eight_core_replay_hardening_tests
        tests/unit/smp_eight_core_replay_hardening_tests.cpp
    )
    target_link_libraries(smp_eight_core_replay_hardening_tests PRIVATE winios_core)
    winios_set_warnings(smp_eight_core_replay_hardening_tests)
    add_test(NAME smp_eight_core_replay_hardening_tests COMMAND smp_eight_core_replay_hardening_tests)

    add_executable(smp_long_duration_replay_tests
        tests/unit/smp_long_duration_replay_tests.cpp
    )
    target_link_libraries(smp_long_duration_replay_tests PRIVATE winios_core)
    winios_set_warnings(smp_long_duration_replay_tests)
    add_test(NAME smp_long_duration_replay_tests COMMAND smp_long_duration_replay_tests)

    add_executable(smp_cross_topology_tests
        tests/unit/smp_cross_topology_tests.cpp
    )
    target_link_libraries(smp_cross_topology_tests PRIVATE winios_core)
    winios_set_warnings(smp_cross_topology_tests)
    add_test(NAME smp_cross_topology_tests COMMAND smp_cross_topology_tests)

    add_executable(smp_independent_state_validation_tests
        tests/unit/smp_independent_state_validation_tests.cpp
    )
    target_link_libraries(smp_independent_state_validation_tests PRIVATE winios_core)
    winios_set_warnings(smp_independent_state_validation_tests)
    add_test(NAME smp_independent_state_validation_tests COMMAND smp_independent_state_validation_tests)

    add_executable(smp_event_corruption_stress_tests
        tests/unit/smp_event_corruption_stress_tests.cpp
    )
    target_link_libraries(smp_event_corruption_stress_tests PRIVATE winios_core)
    winios_set_warnings(smp_event_corruption_stress_tests)
    add_test(NAME smp_event_corruption_stress_tests COMMAND smp_event_corruption_stress_tests)

    add_executable(smp_large_snapshot_stress_tests
        tests/unit/smp_large_snapshot_stress_tests.cpp
    )
    target_link_libraries(smp_large_snapshot_stress_tests PRIVATE winios_core)
    winios_set_warnings(smp_large_snapshot_stress_tests)
    add_test(NAME smp_large_snapshot_stress_tests COMMAND smp_large_snapshot_stress_tests)

    add_executable(smp_scheduler_fairness_tests
        tests/unit/smp_scheduler_fairness_tests.cpp
    )
    target_link_libraries(smp_scheduler_fairness_tests PRIVATE winios_core)
    winios_set_warnings(smp_scheduler_fairness_tests)
    add_test(NAME smp_scheduler_fairness_tests COMMAND smp_scheduler_fairness_tests)

    add_executable(smp_interrupt_timer_stress_tests
        tests/unit/smp_interrupt_timer_stress_tests.cpp
    )
    target_link_libraries(smp_interrupt_timer_stress_tests PRIVATE winios_core)
    winios_set_warnings(smp_interrupt_timer_stress_tests)
    add_test(NAME smp_interrupt_timer_stress_tests COMMAND smp_interrupt_timer_stress_tests)

    add_executable(smp_replay_performance_profile
        tests/unit/smp_replay_performance_profile.cpp
    )
    target_link_libraries(smp_replay_performance_profile PRIVATE winios_core)
    winios_set_warnings(smp_replay_performance_profile)
    add_test(NAME smp_replay_performance_profile COMMAND smp_replay_performance_profile)

    add_executable(virtual_device_bus_tests
        tests/unit/virtual_device_bus_tests.cpp
    )
    target_link_libraries(virtual_device_bus_tests PRIVATE winios_core)
    winios_set_warnings(virtual_device_bus_tests)
    add_test(NAME virtual_device_bus_tests COMMAND virtual_device_bus_tests)

    add_executable(virtual_dma_descriptor_tests
        tests/unit/virtual_dma_descriptor_tests.cpp
    )
    target_link_libraries(virtual_dma_descriptor_tests PRIVATE winios_core)
    winios_set_warnings(virtual_dma_descriptor_tests)
    add_test(NAME virtual_dma_descriptor_tests COMMAND virtual_dma_descriptor_tests)

    add_executable(virtual_dma_memory_integrity_tests
        tests/unit/virtual_dma_memory_integrity_tests.cpp
    )
    target_link_libraries(virtual_dma_memory_integrity_tests PRIVATE winios_core)
    winios_set_warnings(virtual_dma_memory_integrity_tests)
    add_test(NAME virtual_dma_memory_integrity_tests COMMAND virtual_dma_memory_integrity_tests)

    add_executable(virtual_dma_snapshot_tests
        tests/unit/virtual_dma_snapshot_tests.cpp
    )
    target_link_libraries(virtual_dma_snapshot_tests PRIVATE winios_core)
    winios_set_warnings(virtual_dma_snapshot_tests)
    add_test(NAME virtual_dma_snapshot_tests COMMAND virtual_dma_snapshot_tests)

    add_executable(virtual_dma_smp_tests
        tests/unit/virtual_dma_smp_tests.cpp
    )
    target_link_libraries(virtual_dma_smp_tests PRIVATE winios_core)
    winios_set_warnings(virtual_dma_smp_tests)
    add_test(NAME virtual_dma_smp_tests COMMAND virtual_dma_smp_tests)

    add_executable(virtual_dma_benchmark
        tests/unit/virtual_dma_benchmark.cpp
    )
    target_link_libraries(virtual_dma_benchmark PRIVATE winios_core)
    winios_set_warnings(virtual_dma_benchmark)

    add_executable(smp_eight_core_replay_benchmark
        tests/unit/smp_eight_core_replay_benchmark.cpp
    )
    target_link_libraries(smp_eight_core_replay_benchmark PRIVATE winios_core)
    winios_set_warnings(smp_eight_core_replay_benchmark)

        add_executable(dma_payload_store_tests
        tests/unit/dma_payload_store_tests.cpp
    )
    target_link_libraries(dma_payload_store_tests PRIVATE winios_core)
    winios_set_warnings(dma_payload_store_tests)
    add_test(NAME dma_payload_store_tests COMMAND dma_payload_store_tests)

    add_executable(dma_recording_replay_tests
        tests/unit/dma_recording_replay_tests.cpp
    )
    target_link_libraries(dma_recording_replay_tests PRIVATE winios_core)
    winios_set_warnings(dma_recording_replay_tests)
    add_test(NAME dma_recording_replay_tests COMMAND dma_recording_replay_tests)

    add_executable(dma_smp_determinism_tests
        tests/unit/dma_smp_determinism_tests.cpp
    )
    target_link_libraries(dma_smp_determinism_tests PRIVATE winios_core)
    winios_set_warnings(dma_smp_determinism_tests)
    add_test(NAME dma_smp_determinism_tests COMMAND dma_smp_determinism_tests)

    add_executable(dma_adversarial_tests
        tests/unit/dma_adversarial_tests.cpp
    )
    target_link_libraries(dma_adversarial_tests PRIVATE winios_core)
    winios_set_warnings(dma_adversarial_tests)
    add_test(NAME dma_adversarial_tests COMMAND dma_adversarial_tests)

    add_executable(dma_benchmark
        tests/unit/dma_benchmark.cpp
    )
    target_link_libraries(dma_benchmark PRIVATE winios_core)
    winios_set_warnings(dma_benchmark)

    add_executable(smp_scalability_benchmark
        tests/unit/smp_scalability_benchmark.cpp
    )
    target_link_libraries(smp_scalability_benchmark PRIVATE winios_core)
    winios_set_warnings(smp_scalability_benchmark)

    add_executable(dma_crash_recovery_tests
        tests/unit/dma_crash_recovery_tests.cpp
    )
    target_link_libraries(dma_crash_recovery_tests PRIVATE winios_core)
    winios_set_warnings(dma_crash_recovery_tests)
    add_test(NAME dma_crash_recovery_tests COMMAND dma_crash_recovery_tests)

    add_executable(dma_replay_checkpoint_tests
        tests/unit/dma_replay_checkpoint_tests.cpp
    )
    target_link_libraries(dma_replay_checkpoint_tests PRIVATE winios_core)
    winios_set_warnings(dma_replay_checkpoint_tests)
    add_test(NAME dma_replay_checkpoint_tests COMMAND dma_replay_checkpoint_tests)

    add_executable(dma_snapshot_continuation_tests
        tests/unit/dma_snapshot_continuation_tests.cpp
    )
    target_link_libraries(dma_snapshot_continuation_tests PRIVATE winios_core)
    winios_set_warnings(dma_snapshot_continuation_tests)
    add_test(NAME dma_snapshot_continuation_tests COMMAND dma_snapshot_continuation_tests)

    add_executable(dma_long_duration_stress_tests
        tests/unit/dma_long_duration_stress_tests.cpp
    )
    target_link_libraries(dma_long_duration_stress_tests PRIVATE winios_core)
    winios_set_warnings(dma_long_duration_stress_tests)
    add_test(NAME dma_long_duration_stress_tests COMMAND dma_long_duration_stress_tests)

    add_executable(differential_validation_tests
        tests/unit/differential_validation_tests.cpp
    )
    target_link_libraries(differential_validation_tests PRIVATE winios_core)
    winios_set_warnings(differential_validation_tests)
    add_test(NAME differential_validation_tests COMMAND differential_validation_tests)

    add_executable(independent_recording_recovery_tests
        tests/unit/independent_recording_recovery_tests.cpp
    )
    target_link_libraries(independent_recording_recovery_tests PRIVATE winios_core)
    winios_set_warnings(independent_recording_recovery_tests)
    add_test(NAME independent_recording_recovery_tests COMMAND independent_recording_recovery_tests)

    add_executable(smp_endurance_certification_tests
        tests/unit/smp_endurance_certification_tests.cpp
    )
    target_link_libraries(smp_endurance_certification_tests PRIVATE winios_core)
    winios_set_warnings(smp_endurance_certification_tests)
    add_test(NAME smp_endurance_certification_tests COMMAND smp_endurance_certification_tests)

    add_executable(dma_recovery_benchmark
        tests/unit/dma_recovery_benchmark.cpp
    )
    target_link_libraries(dma_recovery_benchmark PRIVATE winios_core)
    winios_set_warnings(dma_recovery_benchmark)

    add_executable(inferno_integration_tests
        tests/integration/inferno_integration_tests.cpp
    )
    target_link_libraries(inferno_integration_tests PRIVATE winios_core)
    target_include_directories(inferno_integration_tests PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/tests/unit")
    winios_set_warnings(inferno_integration_tests)
    add_test(NAME inferno_integration_tests COMMAND inferno_integration_tests)
    set_tests_properties(inferno_integration_tests PROPERTIES
        SKIP_RETURN_CODE 77
        LABELS "integration"
        TIMEOUT 300)

    set_tests_properties(memory_tests cpu_tests debugger_tests loader_tests runtime_tests
                         trace_schema_tests trace_ring_buffer_tests
                         trace_serializer_tests trace_file_writer_tests trace_file_reader_tests
                         trace_config_tests trace_manager_tests trace_pipeline_tests
                         cpu_trace_tests cpu_trace_pipeline_tests
                         branch_trace_tests branch_trace_pipeline_tests
                         exception_trace_tests exception_trace_pipeline_tests
                         sysreg_trace_tests sysreg_trace_pipeline_tests
                         memory_trace_tests memory_trace_pipeline_tests
                         debug_trace_tests debug_trace_pipeline_tests
                         interrupt_trace_tests interrupt_trace_pipeline_tests
                         cpu_lifecycle_trace_tests context_change_trace_tests lifecycle_trace_pipeline_tests
                         timer_trace_tests timer_trace_pipeline_tests
                         trace_analyzer_tests trace_analysis_pipeline_tests
                         snapshot_tests sndl_tests replay_tests replay_hardening_tests
                         replay_scalability_tests smp_foundation_tests smp_snapshot_tests smp_sndl_v2_tests sndl_v2_hardening_tests
                         smp_replay_tests smp_four_core_replay_tests smp_topology_scalability_tests smp_eight_core_architecture_tests smp_eight_core_replay_tests smp_eight_core_replay_hardening_tests
                         smp_cross_topology_tests smp_independent_state_validation_tests smp_event_corruption_stress_tests smp_large_snapshot_stress_tests smp_scheduler_fairness_tests smp_interrupt_timer_stress_tests smp_replay_performance_profile
                         virtual_device_bus_tests virtual_dma_descriptor_tests virtual_dma_memory_integrity_tests virtual_dma_snapshot_tests virtual_dma_smp_tests dma_payload_store_tests dma_recording_replay_tests dma_smp_determinism_tests dma_adversarial_tests dma_crash_recovery_tests dma_replay_checkpoint_tests dma_snapshot_continuation_tests dma_long_duration_stress_tests differential_validation_tests independent_recording_recovery_tests smp_endurance_certification_tests
                         PROPERTIES TIMEOUT 180)
    set_tests_properties(smp_long_duration_replay_tests PROPERTIES TIMEOUT 400)
    set_tests_properties(threading_tests PROPERTIES TIMEOUT 120)
    set_tests_properties(inferno_launcher_tests PROPERTIES TIMEOUT 120)
endif()

# Phase 52 Stage 35 Tests
add_executable(architectural_state_integrity_tests tests/unit/architectural_state_integrity_tests.cpp)
target_link_libraries(architectural_state_integrity_tests PRIVATE winios_core)
add_test(NAME ArchitecturalStateIntegrityTests COMMAND architectural_state_integrity_tests)

add_executable(mmu_conformance_tests tests/unit/mmu_conformance_tests.cpp)
target_link_libraries(mmu_conformance_tests PRIVATE winios_core)
add_test(NAME MmuConformanceTests COMMAND mmu_conformance_tests)

add_executable(gic_memory_ordering_tests tests/unit/gic_memory_ordering_tests.cpp)
target_link_libraries(gic_memory_ordering_tests PRIVATE winios_core)
add_test(NAME GicMemoryOrderingTests COMMAND gic_memory_ordering_tests)

# Phase 52 Stage 36 Tests
add_executable(system_register_conformance_tests tests/unit/system_register_conformance_tests.cpp)
target_link_libraries(system_register_conformance_tests PRIVATE winios_core)
add_test(NAME SystemRegisterConformanceTests COMMAND system_register_conformance_tests)

# Phase 52 Stage 37 Tests
add_executable(mmu_cpacr_conformance_tests tests/unit/mmu_cpacr_conformance_tests.cpp)
target_link_libraries(mmu_cpacr_conformance_tests PRIVATE winios_core)
add_test(NAME MmuCpacrConformanceTests COMMAND mmu_cpacr_conformance_tests)

# Phase 52 Stage 38 Tests
add_executable(stage38_interrupt_exception_tests tests/unit/stage38_interrupt_exception_tests.cpp)
target_link_libraries(stage38_interrupt_exception_tests PRIVATE winios_core)
add_test(NAME ArchitecturalExceptionDeliveryTests COMMAND stage38_interrupt_exception_tests --suite 1)
add_test(NAME ExceptionVectorSelectionTests COMMAND stage38_interrupt_exception_tests --suite 2)
add_test(NAME EretStateValidationTests COMMAND stage38_interrupt_exception_tests --suite 3)
add_test(NAME DaifInterruptMaskingTests COMMAND stage38_interrupt_exception_tests --suite 4)
add_test(NAME GicInterruptLifecycleTests COMMAND stage38_interrupt_exception_tests --suite 5)
add_test(NAME GicPriorityAndPreemptionTests COMMAND stage38_interrupt_exception_tests --suite 6)
add_test(NAME GicSystemRegisterTests COMMAND stage38_interrupt_exception_tests --suite 7)
add_test(NAME VirtualTimerConformanceTests COMMAND stage38_interrupt_exception_tests --suite 8)
add_test(NAME TimerPpiIntegrationTests COMMAND stage38_interrupt_exception_tests --suite 9)
add_test(NAME SmpInterruptDeterminismTests COMMAND stage38_interrupt_exception_tests --suite 10)
add_test(NAME ExceptionInterruptReplayTests COMMAND stage38_interrupt_exception_tests --suite 11)
add_test(NAME Stage38SnapshotRestoreTests COMMAND stage38_interrupt_exception_tests --suite 12)
add_test(NAME Stage38ReferenceDifferentialTests COMMAND stage38_interrupt_exception_tests --suite 13)
add_test(NAME Stage38FuzzAndEnduranceTests COMMAND stage38_interrupt_exception_tests --suite 14)

# Phase 52 Stage 39 Tests
add_executable(stage39_debug_tests tests/unit/stage39_debug_tests.cpp)
target_link_libraries(stage39_debug_tests PRIVATE winios_core)
add_test(NAME DebugRegisterArchitectureTests COMMAND stage39_debug_tests --suite 1)
add_test(NAME HardwareBreakpointMatchingTests COMMAND stage39_debug_tests --suite 2)
add_test(NAME HardwareWatchpointMatchingTests COMMAND stage39_debug_tests --suite 3)
add_test(NAME DebugPrivilegeEnforcementTests COMMAND stage39_debug_tests --suite 4)
add_test(NAME DebugExceptionSyndromeTests COMMAND stage39_debug_tests --suite 5)
add_test(NAME DebugVectorSelectionTests COMMAND stage39_debug_tests --suite 6)
add_test(NAME SingleStepExecutionTests COMMAND stage39_debug_tests --suite 7)
add_test(NAME DebugMmuInteractionTests COMMAND stage39_debug_tests --suite 8)
add_test(NAME DebugSmpIsolationTests COMMAND stage39_debug_tests --suite 9)
add_test(NAME DebugSnapshotReplayTests COMMAND stage39_debug_tests --suite 10)
add_test(NAME DebugReferenceDifferentialTests COMMAND stage39_debug_tests --suite 11)
add_test(NAME Stage39DebugFuzzTests COMMAND stage39_debug_tests --suite 12)
add_test(NAME Stage39DebugEnduranceTests COMMAND stage39_debug_tests --suite 13)

# Campaign 198 Stage 1 Tests
add_executable(stage198_1_unified_memory_tests tests/unit/stage198_1_unified_memory_tests.cpp)
target_link_libraries(stage198_1_unified_memory_tests PRIVATE winios_core)
winios_set_warnings(stage198_1_unified_memory_tests)
add_test(NAME stage198_1_unified_memory_tests COMMAND stage198_1_unified_memory_tests)

# Campaign 198 Stage 2 Tests
add_executable(stage198_2_memory_attribute_tests tests/unit/stage198_2_memory_attribute_tests.cpp)
target_link_libraries(stage198_2_memory_attribute_tests PRIVATE winios_core)
winios_set_warnings(stage198_2_memory_attribute_tests)
add_test(NAME stage198_2_memory_attribute_tests COMMAND stage198_2_memory_attribute_tests)

# Campaign 198 Stage 3 Tests
add_executable(stage198_3_cross_core_translation_tests tests/unit/stage198_3_cross_core_translation_tests.cpp)
target_link_libraries(stage198_3_cross_core_translation_tests PRIVATE winios_core)
winios_set_warnings(stage198_3_cross_core_translation_tests)
add_test(NAME stage198_3_cross_core_translation_tests COMMAND stage198_3_cross_core_translation_tests)

# Campaign 198 Stage 5 Tests
add_executable(stage198_5_data_cache_tests tests/unit/stage198_5_data_cache_tests.cpp)
target_link_libraries(stage198_5_data_cache_tests PRIVATE winios_core)
winios_set_warnings(stage198_5_data_cache_tests)
add_test(NAME stage198_5_data_cache_tests COMMAND stage198_5_data_cache_tests)

# Campaign 198 Stage 6 Tests
add_executable(stage198_6_icache_sync_tests tests/unit/stage198_6_icache_sync_tests.cpp)
target_link_libraries(stage198_6_icache_sync_tests PRIVATE winios_core)
winios_set_warnings(stage198_6_icache_sync_tests)
add_test(NAME stage198_6_icache_sync_tests COMMAND stage198_6_icache_sync_tests)

# Campaign 198 Stage 7 Tests
add_executable(stage198_7_coherency_protocol_tests tests/unit/stage198_7_coherency_protocol_tests.cpp)
target_link_libraries(stage198_7_coherency_protocol_tests PRIVATE winios_core)
winios_set_warnings(stage198_7_coherency_protocol_tests)
add_test(NAME stage198_7_coherency_protocol_tests COMMAND stage198_7_coherency_protocol_tests)

# Campaign 198 Stage 8 Tests
add_executable(stage198_8_dma_memory_tests tests/unit/stage198_8_dma_memory_tests.cpp)
target_link_libraries(stage198_8_dma_memory_tests PRIVATE winios_core)
winios_set_warnings(stage198_8_dma_memory_tests)
add_test(NAME stage198_8_dma_memory_tests COMMAND stage198_8_dma_memory_tests)

# Campaign 198 Stage 9 Tests
add_executable(stage198_9_dma_visibility_tests tests/unit/stage198_9_dma_visibility_tests.cpp)
target_link_libraries(stage198_9_dma_visibility_tests PRIVATE winios_core)
winios_set_warnings(stage198_9_dma_visibility_tests)
add_test(NAME stage198_9_dma_visibility_tests COMMAND stage198_9_dma_visibility_tests)

# Campaign 198 Stage 10 Tests
add_executable(stage198_10_dma_concurrency_tests tests/unit/stage198_10_dma_concurrency_tests.cpp)
target_link_libraries(stage198_10_dma_concurrency_tests PRIVATE winios_core)
winios_set_warnings(stage198_10_dma_concurrency_tests)
add_test(NAME stage198_10_dma_concurrency_tests COMMAND stage198_10_dma_concurrency_tests)

# Campaign 198 Stage 11 Tests
add_executable(stage198_11_eight_core_memory_tests tests/unit/stage198_11_eight_core_memory_tests.cpp)
target_link_libraries(stage198_11_eight_core_memory_tests PRIVATE winios_core)
winios_set_warnings(stage198_11_eight_core_memory_tests)
add_test(NAME stage198_11_eight_core_memory_tests COMMAND stage198_11_eight_core_memory_tests)

# Campaign 198 Stage 12 Tests
add_executable(stage198_12_atomic_integration_tests tests/unit/stage198_12_atomic_integration_tests.cpp)
target_link_libraries(stage198_12_atomic_integration_tests PRIVATE winios_core)
winios_set_warnings(stage198_12_atomic_integration_tests)
add_test(NAME stage198_12_atomic_integration_tests COMMAND stage198_12_atomic_integration_tests)

# Campaign 198 Stage 13 Tests
add_executable(stage198_13_advanced_smp_litmus_tests tests/unit/stage198_13_advanced_smp_litmus_tests.cpp)
target_link_libraries(stage198_13_advanced_smp_litmus_tests PRIVATE winios_core)
winios_set_warnings(stage198_13_advanced_smp_litmus_tests)
add_test(NAME stage198_13_advanced_smp_litmus_tests COMMAND stage198_13_advanced_smp_litmus_tests)

# Campaign 198 Stage 14 Tests
add_executable(stage198_14_snapshot_memory_tests tests/unit/stage198_14_snapshot_memory_tests.cpp)
target_link_libraries(stage198_14_snapshot_memory_tests PRIVATE winios_core)
winios_set_warnings(stage198_14_snapshot_memory_tests)
add_test(NAME stage198_14_snapshot_memory_tests COMMAND stage198_14_snapshot_memory_tests)

# Campaign 198 Stage 15 Tests
add_executable(stage198_15_deterministic_replay_tests tests/unit/stage198_15_deterministic_replay_tests.cpp)
target_link_libraries(stage198_15_deterministic_replay_tests PRIVATE winios_core)
winios_set_warnings(stage198_15_deterministic_replay_tests)
add_test(NAME stage198_15_deterministic_replay_tests COMMAND stage198_15_deterministic_replay_tests)

# Campaign 198 Stage 16 Tests
add_executable(stage198_16_crash_recovery_tests tests/unit/stage198_16_crash_recovery_tests.cpp)
target_link_libraries(stage198_16_crash_recovery_tests PRIVATE winios_core)
winios_set_warnings(stage198_16_crash_recovery_tests)
add_test(NAME stage198_16_crash_recovery_tests COMMAND stage198_16_crash_recovery_tests)

# Campaign 198 Stage 17 Tests
add_executable(stage198_17_guest_workload_tests tests/unit/stage198_17_guest_workload_tests.cpp)
target_link_libraries(stage198_17_guest_workload_tests PRIVATE winios_core)
winios_set_warnings(stage198_17_guest_workload_tests)
add_test(NAME stage198_17_guest_workload_tests COMMAND stage198_17_guest_workload_tests)

# Campaign 198 Stage 18 Tests
add_executable(stage198_18_differential_validation_tests tests/unit/stage198_18_differential_validation_tests.cpp)
target_link_libraries(stage198_18_differential_validation_tests PRIVATE winios_core)
winios_set_warnings(stage198_18_differential_validation_tests)
add_test(NAME stage198_18_differential_validation_tests COMMAND stage198_18_differential_validation_tests)

# Campaign 199: Advanced ARM64e Virtual Platform, Stage-2 Translation, IOMMU, DMA Isolation, Pointer Authentication & Device Architecture
add_executable(stage199_1_stage2_translation_tests tests/unit/stage199_1_stage2_translation_tests.cpp)
target_link_libraries(stage199_1_stage2_translation_tests PRIVATE winios_core)
winios_set_warnings(stage199_1_stage2_translation_tests)
add_test(NAME stage199_1_stage2_translation_tests COMMAND stage199_1_stage2_translation_tests)

add_executable(stage199_2_combined_translation_tests tests/unit/stage199_2_combined_translation_tests.cpp)
target_link_libraries(stage199_2_combined_translation_tests PRIVATE winios_core)
winios_set_warnings(stage199_2_combined_translation_tests)
add_test(NAME stage199_2_combined_translation_tests COMMAND stage199_2_combined_translation_tests)

add_executable(stage199_3_stage2_tlb_invalidation_tests tests/unit/stage199_3_stage2_tlb_invalidation_tests.cpp)
target_link_libraries(stage199_3_stage2_tlb_invalidation_tests PRIVATE winios_core)
winios_set_warnings(stage199_3_stage2_tlb_invalidation_tests)
add_test(NAME stage199_3_stage2_tlb_invalidation_tests COMMAND stage199_3_stage2_tlb_invalidation_tests)

add_executable(stage199_4_iommu_architecture_tests tests/unit/stage199_4_iommu_architecture_tests.cpp)
target_link_libraries(stage199_4_iommu_architecture_tests PRIVATE winios_core)
winios_set_warnings(stage199_4_iommu_architecture_tests)
add_test(NAME stage199_4_iommu_architecture_tests COMMAND stage199_4_iommu_architecture_tests)

add_executable(stage199_5_dma_translation_tests tests/unit/stage199_5_dma_translation_tests.cpp)
target_link_libraries(stage199_5_dma_translation_tests PRIVATE winios_core)
winios_set_warnings(stage199_5_dma_translation_tests)
add_test(NAME stage199_5_dma_translation_tests COMMAND stage199_5_dma_translation_tests)

add_executable(stage199_6_device_isolation_tests tests/unit/stage199_6_device_isolation_tests.cpp)
target_link_libraries(stage199_6_device_isolation_tests PRIVATE winios_core)
winios_set_warnings(stage199_6_device_isolation_tests)
add_test(NAME stage199_6_device_isolation_tests COMMAND stage199_6_device_isolation_tests)

add_executable(stage199_7_iommu_smp_integration_tests tests/unit/stage199_7_iommu_smp_integration_tests.cpp)
target_link_libraries(stage199_7_iommu_smp_integration_tests PRIVATE winios_core)
winios_set_warnings(stage199_7_iommu_smp_integration_tests)
add_test(NAME stage199_7_iommu_smp_integration_tests COMMAND stage199_7_iommu_smp_integration_tests)

add_executable(stage199_9_pac_key_register_tests tests/unit/stage199_9_pac_key_register_tests.cpp)
target_link_libraries(stage199_9_pac_key_register_tests PRIVATE winios_core)
winios_set_warnings(stage199_9_pac_key_register_tests)
add_test(NAME stage199_9_pac_key_register_tests COMMAND stage199_9_pac_key_register_tests)

add_executable(stage199_10_pac_instruction_tests tests/unit/stage199_10_pac_instruction_tests.cpp)
target_link_libraries(stage199_10_pac_instruction_tests PRIVATE winios_core)
winios_set_warnings(stage199_10_pac_instruction_tests)
add_test(NAME stage199_10_pac_instruction_tests COMMAND stage199_10_pac_instruction_tests)

add_executable(stage199_11_pac_fault_tests tests/unit/stage199_11_pac_fault_tests.cpp)
target_link_libraries(stage199_11_pac_fault_tests PRIVATE winios_core)
winios_set_warnings(stage199_11_pac_fault_tests)
add_test(NAME stage199_11_pac_fault_tests COMMAND stage199_11_pac_fault_tests)

add_executable(stage199_12_exception_level_tests tests/unit/stage199_12_exception_level_tests.cpp)
target_link_libraries(stage199_12_exception_level_tests PRIVATE winios_core)
winios_set_warnings(stage199_12_exception_level_tests)
add_test(NAME stage199_12_exception_level_tests COMMAND stage199_12_exception_level_tests)

add_executable(stage199_13_virtual_gic_tests tests/unit/stage199_13_virtual_gic_tests.cpp)
target_link_libraries(stage199_13_virtual_gic_tests PRIVATE winios_core)
winios_set_warnings(stage199_13_virtual_gic_tests)
add_test(NAME stage199_13_virtual_gic_tests COMMAND stage199_13_virtual_gic_tests)

add_executable(stage199_14_multicore_interrupt_tests tests/unit/stage199_14_multicore_interrupt_tests.cpp)
target_link_libraries(stage199_14_multicore_interrupt_tests PRIVATE winios_core)
winios_set_warnings(stage199_14_multicore_interrupt_tests)
add_test(NAME stage199_14_multicore_interrupt_tests COMMAND stage199_14_multicore_interrupt_tests)

add_executable(stage199_15_devicetree_tests tests/unit/stage199_15_devicetree_tests.cpp)
target_link_libraries(stage199_15_devicetree_tests PRIVATE winios_core)
winios_set_warnings(stage199_15_devicetree_tests)
add_test(NAME stage199_15_devicetree_tests COMMAND stage199_15_devicetree_tests)

add_executable(stage199_16_platform_boot_handoff_tests tests/unit/stage199_16_platform_boot_handoff_tests.cpp)
target_link_libraries(stage199_16_platform_boot_handoff_tests PRIVATE winios_core)
winios_set_warnings(stage199_16_platform_boot_handoff_tests)
add_test(NAME stage199_16_platform_boot_handoff_tests COMMAND stage199_16_platform_boot_handoff_tests)

add_executable(stage199_17_snapshot_iommu_pac_tests tests/unit/stage199_17_snapshot_iommu_pac_tests.cpp)
target_link_libraries(stage199_17_snapshot_iommu_pac_tests PRIVATE winios_core)
winios_set_warnings(stage199_17_snapshot_iommu_pac_tests)
add_test(NAME stage199_17_snapshot_iommu_pac_tests COMMAND stage199_17_snapshot_iommu_pac_tests)

add_executable(stage199_18_guest_workload_tests tests/unit/stage199_18_guest_workload_tests.cpp)
target_link_libraries(stage199_18_guest_workload_tests PRIVATE winios_core)
winios_set_warnings(stage199_18_guest_workload_tests)
add_test(NAME stage199_18_guest_workload_tests COMMAND stage199_18_guest_workload_tests)

# ==============================================================================
# Campaign 200: Advanced ARM64e Integration, Architectural Conformance, Security Validation & Genuine Guest Execution
# ==============================================================================
add_executable(stage200_3_stage1_translation_tests tests/unit/stage200_3_stage1_translation_tests.cpp)
target_link_libraries(stage200_3_stage1_translation_tests PRIVATE winios_core)
winios_set_warnings(stage200_3_stage1_translation_tests)
add_test(NAME stage200_3_stage1_translation_tests COMMAND stage200_3_stage1_translation_tests)

add_executable(stage200_4_stage2_translation_tests tests/unit/stage200_4_stage2_translation_tests.cpp)
target_link_libraries(stage200_4_stage2_translation_tests PRIVATE winios_core)
winios_set_warnings(stage200_4_stage2_translation_tests)
add_test(NAME stage200_4_stage2_translation_tests COMMAND stage200_4_stage2_translation_tests)

add_executable(stage200_5_combined_fault_propagation_tests tests/unit/stage200_5_combined_fault_propagation_tests.cpp)
target_link_libraries(stage200_5_combined_fault_propagation_tests PRIVATE winios_core)
winios_set_warnings(stage200_5_combined_fault_propagation_tests)
add_test(NAME stage200_5_combined_fault_propagation_tests COMMAND stage200_5_combined_fault_propagation_tests)

add_executable(stage200_6_tlb_concurrency_tests tests/unit/stage200_6_tlb_concurrency_tests.cpp)
target_link_libraries(stage200_6_tlb_concurrency_tests PRIVATE winios_core)
winios_set_warnings(stage200_6_tlb_concurrency_tests)
add_test(NAME stage200_6_tlb_concurrency_tests COMMAND stage200_6_tlb_concurrency_tests)

add_executable(stage200_7_memory_cache_integration_tests tests/unit/stage200_7_memory_cache_integration_tests.cpp)
target_link_libraries(stage200_7_memory_cache_integration_tests PRIVATE winios_core)
winios_set_warnings(stage200_7_memory_cache_integration_tests)
add_test(NAME stage200_7_memory_cache_integration_tests COMMAND stage200_7_memory_cache_integration_tests)

add_executable(stage200_8_iommu_lifecycle_tests tests/unit/stage200_8_iommu_lifecycle_tests.cpp)
target_link_libraries(stage200_8_iommu_lifecycle_tests PRIVATE winios_core)
winios_set_warnings(stage200_8_iommu_lifecycle_tests)
add_test(NAME stage200_8_iommu_lifecycle_tests COMMAND stage200_8_iommu_lifecycle_tests)

add_executable(stage200_9_iova_fault_tests tests/unit/stage200_9_iova_fault_tests.cpp)
target_link_libraries(stage200_9_iova_fault_tests PRIVATE winios_core)
winios_set_warnings(stage200_9_iova_fault_tests)
add_test(NAME stage200_9_iova_fault_tests COMMAND stage200_9_iova_fault_tests)

add_executable(stage200_10_dma_coherency_tests tests/unit/stage200_10_dma_coherency_tests.cpp)
target_link_libraries(stage200_10_dma_coherency_tests PRIVATE winios_core)
winios_set_warnings(stage200_10_dma_coherency_tests)
add_test(NAME stage200_10_dma_coherency_tests COMMAND stage200_10_dma_coherency_tests)

add_executable(stage200_11_dma_interrupt_tests tests/unit/stage200_11_dma_interrupt_tests.cpp)
target_link_libraries(stage200_11_dma_interrupt_tests PRIVATE winios_core)
winios_set_warnings(stage200_11_dma_interrupt_tests)
add_test(NAME stage200_11_dma_interrupt_tests COMMAND stage200_11_dma_interrupt_tests)

add_executable(stage200_12_pac_conformance_tests tests/unit/stage200_12_pac_conformance_tests.cpp)
target_link_libraries(stage200_12_pac_conformance_tests PRIVATE winios_core)
winios_set_warnings(stage200_12_pac_conformance_tests)
add_test(NAME stage200_12_pac_conformance_tests COMMAND stage200_12_pac_conformance_tests)

add_executable(stage200_13_pac_isolation_tests tests/unit/stage200_13_pac_isolation_tests.cpp)
target_link_libraries(stage200_13_pac_isolation_tests PRIVATE winios_core)
winios_set_warnings(stage200_13_pac_isolation_tests)
add_test(NAME stage200_13_pac_isolation_tests COMMAND stage200_13_pac_isolation_tests)

add_executable(stage200_14_pac_exception_tests tests/unit/stage200_14_pac_exception_tests.cpp)
target_link_libraries(stage200_14_pac_exception_tests PRIVATE winios_core)
winios_set_warnings(stage200_14_pac_exception_tests)
add_test(NAME stage200_14_pac_exception_tests COMMAND stage200_14_pac_exception_tests)

add_executable(stage200_15_exception_level_tests tests/unit/stage200_15_exception_level_tests.cpp)
target_link_libraries(stage200_15_exception_level_tests PRIVATE winios_core)
winios_set_warnings(stage200_15_exception_level_tests)
add_test(NAME stage200_15_exception_level_tests COMMAND stage200_15_exception_level_tests)

add_executable(stage200_16_gicv3_conformance_tests tests/unit/stage200_16_gicv3_conformance_tests.cpp)
target_link_libraries(stage200_16_gicv3_conformance_tests PRIVATE winios_core)
winios_set_warnings(stage200_16_gicv3_conformance_tests)
add_test(NAME stage200_16_gicv3_conformance_tests COMMAND stage200_16_gicv3_conformance_tests)

add_executable(stage200_17_multicore_interrupt_race_tests tests/unit/stage200_17_multicore_interrupt_race_tests.cpp)
target_link_libraries(stage200_17_multicore_interrupt_race_tests PRIVATE winios_core)
winios_set_warnings(stage200_17_multicore_interrupt_race_tests)
add_test(NAME stage200_17_multicore_interrupt_race_tests COMMAND stage200_17_multicore_interrupt_race_tests)

add_executable(stage200_18_devicetree_consistency_tests tests/unit/stage200_18_devicetree_consistency_tests.cpp)
target_link_libraries(stage200_18_devicetree_consistency_tests PRIVATE winios_core)
winios_set_warnings(stage200_18_devicetree_consistency_tests)
add_test(NAME stage200_18_devicetree_consistency_tests COMMAND stage200_18_devicetree_consistency_tests)

add_executable(stage200_19_boot_handoff_tests tests/unit/stage200_19_boot_handoff_tests.cpp)
target_link_libraries(stage200_19_boot_handoff_tests PRIVATE winios_core)
winios_set_warnings(stage200_19_boot_handoff_tests)
add_test(NAME stage200_19_boot_handoff_tests COMMAND stage200_19_boot_handoff_tests)

add_executable(stage200_20_complete_snapshot_tests tests/unit/stage200_20_complete_snapshot_tests.cpp)
target_link_libraries(stage200_20_complete_snapshot_tests PRIVATE winios_core)
winios_set_warnings(stage200_20_complete_snapshot_tests)
add_test(NAME stage200_20_complete_snapshot_tests COMMAND stage200_20_complete_snapshot_tests)

add_executable(stage200_21_snapshot_recovery_tests tests/unit/stage200_21_snapshot_recovery_tests.cpp)
target_link_libraries(stage200_21_snapshot_recovery_tests PRIVATE winios_core)
winios_set_warnings(stage200_21_snapshot_recovery_tests)
add_test(NAME stage200_21_snapshot_recovery_tests COMMAND stage200_21_snapshot_recovery_tests)

add_executable(stage200_22_deterministic_replay_tests tests/unit/stage200_22_deterministic_replay_tests.cpp)
target_link_libraries(stage200_22_deterministic_replay_tests PRIVATE winios_core)
winios_set_warnings(stage200_22_deterministic_replay_tests)
add_test(NAME stage200_22_deterministic_replay_tests COMMAND stage200_22_deterministic_replay_tests)

add_executable(stage200_23_guest_workload_tests tests/unit/stage200_23_guest_workload_tests.cpp)
target_link_libraries(stage200_23_guest_workload_tests PRIVATE winios_core)
winios_set_warnings(stage200_23_guest_workload_tests)
add_test(NAME stage200_23_guest_workload_tests COMMAND stage200_23_guest_workload_tests)

# ==============================================================================
# WinIOS Campaign 201 Independent Verification & Architecture Truth Test Suites
# ==============================================================================
add_executable(stage201_5_arm64_instruction_differential_tests tests/unit/stage201_5_arm64_instruction_differential_tests.cpp)
target_link_libraries(stage201_5_arm64_instruction_differential_tests PRIVATE winios_core)
winios_set_warnings(stage201_5_arm64_instruction_differential_tests)
add_test(NAME stage201_5_arm64_instruction_differential_tests COMMAND stage201_5_arm64_instruction_differential_tests)

add_executable(stage201_6_sysreg_exception_differential_tests tests/unit/stage201_6_sysreg_exception_differential_tests.cpp)
target_link_libraries(stage201_6_sysreg_exception_differential_tests PRIVATE winios_core)
winios_set_warnings(stage201_6_sysreg_exception_differential_tests)
add_test(NAME stage201_6_sysreg_exception_differential_tests COMMAND stage201_6_sysreg_exception_differential_tests)

add_executable(stage201_7_mmu_stage1_differential_tests tests/unit/stage201_7_mmu_stage1_differential_tests.cpp)
target_link_libraries(stage201_7_mmu_stage1_differential_tests PRIVATE winios_core)
winios_set_warnings(stage201_7_mmu_stage1_differential_tests)
add_test(NAME stage201_7_mmu_stage1_differential_tests COMMAND stage201_7_mmu_stage1_differential_tests)

add_executable(stage201_8_stage2_combined_differential_tests tests/unit/stage201_8_stage2_combined_differential_tests.cpp)
target_link_libraries(stage201_8_stage2_combined_differential_tests PRIVATE winios_core)
winios_set_warnings(stage201_8_stage2_combined_differential_tests)
add_test(NAME stage201_8_stage2_combined_differential_tests COMMAND stage201_8_stage2_combined_differential_tests)

add_executable(stage201_10_pac_independent_vector_tests tests/unit/stage201_10_pac_independent_vector_tests.cpp)
target_link_libraries(stage201_10_pac_independent_vector_tests PRIVATE winios_core)
winios_set_warnings(stage201_10_pac_independent_vector_tests)
add_test(NAME stage201_10_pac_independent_vector_tests COMMAND stage201_10_pac_independent_vector_tests)

add_executable(stage201_11_pac_instruction_conformance_tests tests/unit/stage201_11_pac_instruction_conformance_tests.cpp)
target_link_libraries(stage201_11_pac_instruction_conformance_tests PRIVATE winios_core)
winios_set_warnings(stage201_11_pac_instruction_conformance_tests)
add_test(NAME stage201_11_pac_instruction_conformance_tests COMMAND stage201_11_pac_instruction_conformance_tests)

add_executable(stage201_12_pac_context_isolation_tests tests/unit/stage201_12_pac_context_isolation_tests.cpp)
target_link_libraries(stage201_12_pac_context_isolation_tests PRIVATE winios_core)
winios_set_warnings(stage201_12_pac_context_isolation_tests)
add_test(NAME stage201_12_pac_context_isolation_tests COMMAND stage201_12_pac_context_isolation_tests)

add_executable(stage201_13_iommu_stress_tests tests/unit/stage201_13_iommu_stress_tests.cpp)
target_link_libraries(stage201_13_iommu_stress_tests PRIVATE winios_core)
winios_set_warnings(stage201_13_iommu_stress_tests)
add_test(NAME stage201_13_iommu_stress_tests COMMAND stage201_13_iommu_stress_tests)

add_executable(stage201_14_dma_safety_tests tests/unit/stage201_14_dma_safety_tests.cpp)
target_link_libraries(stage201_14_dma_safety_tests PRIVATE winios_core)
winios_set_warnings(stage201_14_dma_safety_tests)
add_test(NAME stage201_14_dma_safety_tests COMMAND stage201_14_dma_safety_tests)

add_executable(stage201_15_gicv3_behavior_tests tests/unit/stage201_15_gicv3_behavior_tests.cpp)
target_link_libraries(stage201_15_gicv3_behavior_tests PRIVATE winios_core)
winios_set_warnings(stage201_15_gicv3_behavior_tests)
add_test(NAME stage201_15_gicv3_behavior_tests COMMAND stage201_15_gicv3_behavior_tests)

add_executable(stage201_16_smp_stress_tests tests/unit/stage201_16_smp_stress_tests.cpp)
target_link_libraries(stage201_16_smp_stress_tests PRIVATE winios_core)
winios_set_warnings(stage201_16_smp_stress_tests)
add_test(NAME stage201_16_smp_stress_tests COMMAND stage201_16_smp_stress_tests)

add_executable(stage201_18_snapshot_restore_tests tests/unit/stage201_18_snapshot_restore_tests.cpp)
target_link_libraries(stage201_18_snapshot_restore_tests PRIVATE winios_core)
winios_set_warnings(stage201_18_snapshot_restore_tests)
add_test(NAME stage201_18_snapshot_restore_tests COMMAND stage201_18_snapshot_restore_tests)

add_executable(stage201_19_snapshot_corruption_tests tests/unit/stage201_19_snapshot_corruption_tests.cpp)
target_link_libraries(stage201_19_snapshot_corruption_tests PRIVATE winios_core)
winios_set_warnings(stage201_19_snapshot_corruption_tests)
add_test(NAME stage201_19_snapshot_corruption_tests COMMAND stage201_19_snapshot_corruption_tests)

add_executable(stage201_20_deterministic_replay_tests tests/unit/stage201_20_deterministic_replay_tests.cpp)
target_link_libraries(stage201_20_deterministic_replay_tests PRIVATE winios_core)
winios_set_warnings(stage201_20_deterministic_replay_tests)
add_test(NAME stage201_20_deterministic_replay_tests COMMAND stage201_20_deterministic_replay_tests)

add_executable(stage201_22_independent_guest_workload_tests tests/unit/stage201_22_independent_guest_workload_tests.cpp)
target_link_libraries(stage201_22_independent_guest_workload_tests PRIVATE winios_core)
winios_set_warnings(stage201_22_independent_guest_workload_tests)
add_test(NAME stage201_22_independent_guest_workload_tests COMMAND stage201_22_independent_guest_workload_tests)

# ==============================================================================
# WinIOS Campaign 202 Darwin Runtime Modernization & IPC Test Suites
# ==============================================================================
add_executable(stage202_9_dyld_modernization_tests tests/unit/stage202_9_dyld_modernization_tests.cpp)
target_link_libraries(stage202_9_dyld_modernization_tests PRIVATE winios_core)
winios_set_warnings(stage202_9_dyld_modernization_tests)
add_test(NAME stage202_9_dyld_modernization_tests COMMAND stage202_9_dyld_modernization_tests)

add_executable(stage202_15_mach_ipc_tests
    tests/unit/stage202_15_mach_ipc_tests.cpp
)
target_link_libraries(stage202_15_mach_ipc_tests PRIVATE winios_core)
winios_set_warnings(stage202_15_mach_ipc_tests)
add_test(NAME stage202_15_mach_ipc_tests COMMAND stage202_15_mach_ipc_tests)

add_executable(stage202_19_el2_stage2_fault_tests
    tests/unit/stage202_19_el2_stage2_fault_tests.cpp
)
target_link_libraries(stage202_19_el2_stage2_fault_tests PRIVATE winios_core)
winios_set_warnings(stage202_19_el2_stage2_fault_tests)
add_test(NAME stage202_19_el2_stage2_fault_tests COMMAND stage202_19_el2_stage2_fault_tests)

add_executable(stage202_22_dma_performance_tests
    tests/unit/stage202_22_dma_performance_tests.cpp
)
target_link_libraries(stage202_22_dma_performance_tests PRIVATE winios_core)
winios_set_warnings(stage202_22_dma_performance_tests)
add_test(NAME stage202_22_dma_performance_tests COMMAND stage202_22_dma_performance_tests)

add_executable(stage202_23_end_to_end_darwin_workload_tests
    tests/unit/stage202_23_end_to_end_darwin_workload_tests.cpp
)
target_link_libraries(stage202_23_end_to_end_darwin_workload_tests PRIVATE winios_core)
winios_set_warnings(stage202_23_end_to_end_darwin_workload_tests)
add_test(NAME stage202_23_end_to_end_darwin_workload_tests COMMAND stage202_23_end_to_end_darwin_workload_tests)

# ==============================================================================
# Campaign 203: Darwin Runtime, Kernel Services & Public Mach-O Compatibility
# ==============================================================================
add_executable(stage203_1_arm64e_chained_fixup_pac_tests
    tests/unit/stage203_1_arm64e_chained_fixup_pac_tests.cpp
)
target_link_libraries(stage203_1_arm64e_chained_fixup_pac_tests PRIVATE winios_core)
winios_set_warnings(stage203_1_arm64e_chained_fixup_pac_tests)
add_test(NAME stage203_1_arm64e_chained_fixup_pac_tests COMMAND stage203_1_arm64e_chained_fixup_pac_tests)

add_executable(stage203_2_el2_syndrome_hpfar_audit_tests
    tests/unit/stage203_2_el2_syndrome_hpfar_audit_tests.cpp
)
target_link_libraries(stage203_2_el2_syndrome_hpfar_audit_tests PRIVATE winios_core)
winios_set_warnings(stage203_2_el2_syndrome_hpfar_audit_tests)
add_test(NAME stage203_2_el2_syndrome_hpfar_audit_tests COMMAND stage203_2_el2_syndrome_hpfar_audit_tests)

add_executable(stage203_3_dma_mach_ipc_audit_tests
    tests/unit/stage203_3_dma_mach_ipc_audit_tests.cpp
)
target_link_libraries(stage203_3_dma_mach_ipc_audit_tests PRIVATE winios_core)
winios_set_warnings(stage203_3_dma_mach_ipc_audit_tests)
add_test(NAME stage203_3_dma_mach_ipc_audit_tests COMMAND stage203_3_dma_mach_ipc_audit_tests)

add_executable(stage203_4_macho_load_command_audit_tests
    tests/unit/stage203_4_macho_load_command_audit_tests.cpp
)
target_link_libraries(stage203_4_macho_load_command_audit_tests PRIVATE winios_core)
winios_set_warnings(stage203_4_macho_load_command_audit_tests)
add_test(NAME stage203_4_macho_load_command_audit_tests COMMAND stage203_4_macho_load_command_audit_tests)

add_executable(stage203_5_dyld_dependency_graph_tests
    tests/unit/stage203_5_dyld_dependency_graph_tests.cpp
)
target_link_libraries(stage203_5_dyld_dependency_graph_tests PRIVATE winios_core)
winios_set_warnings(stage203_5_dyld_dependency_graph_tests)
add_test(NAME stage203_5_dyld_dependency_graph_tests COMMAND stage203_5_dyld_dependency_graph_tests)

add_executable(stage203_6_symbol_resolution_tests
    tests/unit/stage203_6_symbol_resolution_tests.cpp
)
target_link_libraries(stage203_6_symbol_resolution_tests PRIVATE winios_core)
winios_set_warnings(stage203_6_symbol_resolution_tests)
add_test(NAME stage203_6_symbol_resolution_tests COMMAND stage203_6_symbol_resolution_tests)

add_executable(stage203_7_chained_fixup_coverage_tests
    tests/unit/stage203_7_chained_fixup_coverage_tests.cpp
)
target_link_libraries(stage203_7_chained_fixup_coverage_tests PRIVATE winios_core)
winios_set_warnings(stage203_7_chained_fixup_coverage_tests)
add_test(NAME stage203_7_chained_fixup_coverage_tests COMMAND stage203_7_chained_fixup_coverage_tests)

add_executable(stage203_8_relocation_rebase_bind_tests
    tests/unit/stage203_8_relocation_rebase_bind_tests.cpp
)
target_link_libraries(stage203_8_relocation_rebase_bind_tests PRIVATE winios_core)
winios_set_warnings(stage203_8_relocation_rebase_bind_tests)
add_test(NAME stage203_8_relocation_rebase_bind_tests COMMAND stage203_8_relocation_rebase_bind_tests)

add_executable(stage203_9_image_initializer_tests
    tests/unit/stage203_9_image_initializer_tests.cpp
)
target_link_libraries(stage203_9_image_initializer_tests PRIVATE winios_core)
winios_set_warnings(stage203_9_image_initializer_tests)
add_test(NAME stage203_9_image_initializer_tests COMMAND stage203_9_image_initializer_tests)

add_executable(stage203_10_synthetic_dyld_integration_tests
    tests/unit/stage203_10_synthetic_dyld_integration_tests.cpp
)
target_link_libraries(stage203_10_synthetic_dyld_integration_tests PRIVATE winios_core)
winios_set_warnings(stage203_10_synthetic_dyld_integration_tests)
add_test(NAME stage203_10_synthetic_dyld_integration_tests COMMAND stage203_10_synthetic_dyld_integration_tests)

add_executable(stage203_11_vm_object_model_tests
    tests/unit/stage203_11_vm_object_model_tests.cpp
)
target_link_libraries(stage203_11_vm_object_model_tests PRIVATE winios_core)
winios_set_warnings(stage203_11_vm_object_model_tests)
add_test(NAME stage203_11_vm_object_model_tests COMMAND stage203_11_vm_object_model_tests)

add_executable(stage203_12_mmap_foundation_tests
    tests/unit/stage203_12_mmap_foundation_tests.cpp
)
target_link_libraries(stage203_12_mmap_foundation_tests PRIVATE winios_core)
winios_set_warnings(stage203_12_mmap_foundation_tests)
add_test(NAME stage203_12_mmap_foundation_tests COMMAND stage203_12_mmap_foundation_tests)

add_executable(stage203_13_munmap_lifecycle_tests
    tests/unit/stage203_13_munmap_lifecycle_tests.cpp
)
target_link_libraries(stage203_13_munmap_lifecycle_tests PRIVATE winios_core)
winios_set_warnings(stage203_13_munmap_lifecycle_tests)
add_test(NAME stage203_13_munmap_lifecycle_tests COMMAND stage203_13_munmap_lifecycle_tests)

add_executable(stage203_14_mprotect_permission_tests
    tests/unit/stage203_14_mprotect_permission_tests.cpp
)
target_link_libraries(stage203_14_mprotect_permission_tests PRIVATE winios_core)
winios_set_warnings(stage203_14_mprotect_permission_tests)
add_test(NAME stage203_14_mprotect_permission_tests COMMAND stage203_14_mprotect_permission_tests)

add_executable(stage203_15_mach_vm_foundation_tests
    tests/unit/stage203_15_mach_vm_foundation_tests.cpp
)
target_link_libraries(stage203_15_mach_vm_foundation_tests PRIVATE winios_core)
winios_set_warnings(stage203_15_mach_vm_foundation_tests)
add_test(NAME stage203_15_mach_vm_foundation_tests COMMAND stage203_15_mach_vm_foundation_tests)

add_executable(stage203_16_shared_backing_cow_tests
    tests/unit/stage203_16_shared_backing_cow_tests.cpp
)
target_link_libraries(stage203_16_shared_backing_cow_tests PRIVATE winios_core)
winios_set_warnings(stage203_16_shared_backing_cow_tests)
add_test(NAME stage203_16_shared_backing_cow_tests COMMAND stage203_16_shared_backing_cow_tests)

add_executable(stage203_17_mach_ipc_port_sets_notifications_tests
    tests/unit/stage203_17_mach_ipc_port_sets_notifications_tests.cpp
)
target_link_libraries(stage203_17_mach_ipc_port_sets_notifications_tests PRIVATE winios_core)
winios_set_warnings(stage203_17_mach_ipc_port_sets_notifications_tests)
add_test(NAME stage203_17_mach_ipc_port_sets_notifications_tests COMMAND stage203_17_mach_ipc_port_sets_notifications_tests)

add_executable(stage203_18_mach_message_descriptors_tests
    tests/unit/stage203_18_mach_message_descriptors_tests.cpp
)
target_link_libraries(stage203_18_mach_message_descriptors_tests PRIVATE winios_core)
winios_set_warnings(stage203_18_mach_message_descriptors_tests)
add_test(NAME stage203_18_mach_message_descriptors_tests COMMAND stage203_18_mach_message_descriptors_tests)

add_executable(stage203_19_mach_ipc_timeout_cancellation_tests
    tests/unit/stage203_19_mach_ipc_timeout_cancellation_tests.cpp
)
target_link_libraries(stage203_19_mach_ipc_timeout_cancellation_tests PRIVATE winios_core)
winios_set_warnings(stage203_19_mach_ipc_timeout_cancellation_tests)
add_test(NAME stage203_19_mach_ipc_timeout_cancellation_tests COMMAND stage203_19_mach_ipc_timeout_cancellation_tests)

add_executable(stage203_20_darwin_syscall_dispatcher_tests
    tests/unit/stage203_20_darwin_syscall_dispatcher_tests.cpp
)
target_link_libraries(stage203_20_darwin_syscall_dispatcher_tests PRIVATE winios_core)
winios_set_warnings(stage203_20_darwin_syscall_dispatcher_tests)
add_test(NAME stage203_20_darwin_syscall_dispatcher_tests COMMAND stage203_20_darwin_syscall_dispatcher_tests)

add_executable(stage203_21_process_startup_tests
    tests/unit/stage203_21_process_startup_tests.cpp
)
target_link_libraries(stage203_21_process_startup_tests PRIVATE winios_core)
winios_set_warnings(stage203_21_process_startup_tests)
add_test(NAME stage203_21_process_startup_tests COMMAND stage203_21_process_startup_tests)

add_executable(stage203_22_tls_thread_runtime_tests
    tests/unit/stage203_22_tls_thread_runtime_tests.cpp
)
target_link_libraries(stage203_22_tls_thread_runtime_tests PRIVATE winios_core)
winios_set_warnings(stage203_22_tls_thread_runtime_tests)
add_test(NAME stage203_22_tls_thread_runtime_tests COMMAND stage203_22_tls_thread_runtime_tests)

add_executable(stage203_23_end_to_end_darwin_workload_tests
    tests/unit/stage203_23_end_to_end_darwin_workload_tests.cpp
)
target_link_libraries(stage203_23_end_to_end_darwin_workload_tests PRIVATE winios_core)
winios_set_warnings(stage203_23_end_to_end_darwin_workload_tests)
add_test(NAME stage203_23_end_to_end_darwin_workload_tests COMMAND stage203_23_end_to_end_darwin_workload_tests)

# ==============================================================================
# WinIOS Campaign 204 Mach-O Application Execution & Darwin Runtime Tests
# ==============================================================================
add_executable(stage204_1_hpfar_el2_reverification_tests
    tests/unit/stage204_1_hpfar_el2_reverification_tests.cpp
)
target_link_libraries(stage204_1_hpfar_el2_reverification_tests PRIVATE winios_core)
winios_set_warnings(stage204_1_hpfar_el2_reverification_tests)
add_test(NAME stage204_1_hpfar_el2_reverification_tests COMMAND stage204_1_hpfar_el2_reverification_tests)

add_executable(stage204_2_dma_benchmark_reproducibility_tests
    tests/unit/stage204_2_dma_benchmark_reproducibility_tests.cpp
)
target_link_libraries(stage204_2_dma_benchmark_reproducibility_tests PRIVATE winios_core)
winios_set_warnings(stage204_2_dma_benchmark_reproducibility_tests)
add_test(NAME stage204_2_dma_benchmark_reproducibility_tests COMMAND stage204_2_dma_benchmark_reproducibility_tests)

add_executable(stage204_3_mach_ipc_reconciliation_tests
    tests/unit/stage204_3_mach_ipc_reconciliation_tests.cpp
)
target_link_libraries(stage204_3_mach_ipc_reconciliation_tests PRIVATE winios_core)
winios_set_warnings(stage204_3_mach_ipc_reconciliation_tests)
add_test(NAME stage204_3_mach_ipc_reconciliation_tests COMMAND stage204_3_mach_ipc_reconciliation_tests)

add_executable(stage204_4_macho_fixture_corpus_tests
    tests/unit/stage204_4_macho_fixture_corpus_tests.cpp
)
target_link_libraries(stage204_4_macho_fixture_corpus_tests PRIVATE winios_core)
winios_set_warnings(stage204_4_macho_fixture_corpus_tests)
add_test(NAME stage204_4_macho_fixture_corpus_tests COMMAND stage204_4_macho_fixture_corpus_tests)

add_executable(stage204_5_segment_mapping_vm_tests
    tests/unit/stage204_5_segment_mapping_vm_tests.cpp
)
target_link_libraries(stage204_5_segment_mapping_vm_tests PRIVATE winios_core)
winios_set_warnings(stage204_5_segment_mapping_vm_tests)
add_test(NAME stage204_5_segment_mapping_vm_tests COMMAND stage204_5_segment_mapping_vm_tests)

add_executable(stage204_6_export_trie_metadata_tests
    tests/unit/stage204_6_export_trie_metadata_tests.cpp
)
target_link_libraries(stage204_6_export_trie_metadata_tests PRIVATE winios_core)
winios_set_warnings(stage204_6_export_trie_metadata_tests)
add_test(NAME stage204_6_export_trie_metadata_tests COMMAND stage204_6_export_trie_metadata_tests)

add_executable(stage204_7_binding_resolution_tests
    tests/unit/stage204_7_binding_resolution_tests.cpp
)
target_link_libraries(stage204_7_binding_resolution_tests PRIVATE winios_core)
winios_set_warnings(stage204_7_binding_resolution_tests)
add_test(NAME stage204_7_binding_resolution_tests COMMAND stage204_7_binding_resolution_tests)

add_executable(stage204_8_rpath_dependency_identity_tests
    tests/unit/stage204_8_rpath_dependency_identity_tests.cpp
)
target_link_libraries(stage204_8_rpath_dependency_identity_tests PRIVATE winios_core)
winios_set_warnings(stage204_8_rpath_dependency_identity_tests)
add_test(NAME stage204_8_rpath_dependency_identity_tests COMMAND stage204_8_rpath_dependency_identity_tests)

add_executable(stage204_9_loader_relocation_protection_tests
    tests/unit/stage204_9_loader_relocation_protection_tests.cpp
)
target_link_libraries(stage204_9_loader_relocation_protection_tests PRIVATE winios_core)
winios_set_warnings(stage204_9_loader_relocation_protection_tests)
add_test(NAME stage204_9_loader_relocation_protection_tests COMMAND stage204_9_loader_relocation_protection_tests)

add_executable(stage204_10_image_initialization_order_tests
    tests/unit/stage204_10_image_initialization_order_tests.cpp
)
target_link_libraries(stage204_10_image_initialization_order_tests PRIVATE winios_core)
winios_set_warnings(stage204_10_image_initialization_order_tests)
add_test(NAME stage204_10_image_initialization_order_tests COMMAND stage204_10_image_initialization_order_tests)

add_executable(stage204_11_libsystem_compatibility_tests
    tests/unit/stage204_11_libsystem_compatibility_tests.cpp
)
target_link_libraries(stage204_11_libsystem_compatibility_tests PRIVATE winios_core)
winios_set_warnings(stage204_11_libsystem_compatibility_tests)
add_test(NAME stage204_11_libsystem_compatibility_tests COMMAND stage204_11_libsystem_compatibility_tests)

add_executable(stage204_12_vfs_architecture_tests
    tests/unit/stage204_12_vfs_architecture_tests.cpp
)
target_link_libraries(stage204_12_vfs_architecture_tests PRIVATE winios_core)
winios_set_warnings(stage204_12_vfs_architecture_tests)
add_test(NAME stage204_12_vfs_architecture_tests COMMAND stage204_12_vfs_architecture_tests)

add_executable(stage204_13_file_descriptors_io_tests
    tests/unit/stage204_13_file_descriptors_io_tests.cpp
)
target_link_libraries(stage204_13_file_descriptors_io_tests PRIVATE winios_core)
winios_set_warnings(stage204_13_file_descriptors_io_tests)
add_test(NAME stage204_13_file_descriptors_io_tests COMMAND stage204_13_file_descriptors_io_tests)

add_executable(stage204_14_bsd_syscall_dispatcher_tests
    tests/unit/stage204_14_bsd_syscall_dispatcher_tests.cpp
)
target_link_libraries(stage204_14_bsd_syscall_dispatcher_tests PRIVATE winios_core)
winios_set_warnings(stage204_14_bsd_syscall_dispatcher_tests)
add_test(NAME stage204_14_bsd_syscall_dispatcher_tests COMMAND stage204_14_bsd_syscall_dispatcher_tests)

add_executable(stage204_15_process_identity_env_tests
    tests/unit/stage204_15_process_identity_env_tests.cpp
)
target_link_libraries(stage204_15_process_identity_env_tests PRIVATE winios_core)
winios_set_warnings(stage204_15_process_identity_env_tests)
add_test(NAME stage204_15_process_identity_env_tests COMMAND stage204_15_process_identity_env_tests)

add_executable(stage204_16_thread_lifecycle_tests
    tests/unit/stage204_16_thread_lifecycle_tests.cpp
)
target_link_libraries(stage204_16_thread_lifecycle_tests PRIVATE winios_core)
winios_set_warnings(stage204_16_thread_lifecycle_tests)
add_test(NAME stage204_16_thread_lifecycle_tests COMMAND stage204_16_thread_lifecycle_tests)

add_executable(stage204_17_pthread_sync_tests
    tests/unit/stage204_17_pthread_sync_tests.cpp
)
target_link_libraries(stage204_17_pthread_sync_tests PRIVATE winios_core)
winios_set_warnings(stage204_17_pthread_sync_tests)
add_test(NAME stage204_17_pthread_sync_tests COMMAND stage204_17_pthread_sync_tests)

add_executable(stage204_18_instruction_coverage_tests
    tests/unit/stage204_18_instruction_coverage_tests.cpp
)
target_link_libraries(stage204_18_instruction_coverage_tests PRIVATE winios_core)
winios_set_warnings(stage204_18_instruction_coverage_tests)
add_test(NAME stage204_18_instruction_coverage_tests COMMAND stage204_18_instruction_coverage_tests)

add_executable(stage204_19_application_runner_tests
    tests/unit/stage204_19_application_runner_tests.cpp
)
target_link_libraries(stage204_19_application_runner_tests PRIVATE winios_core)
winios_set_warnings(stage204_19_application_runner_tests)
add_test(NAME stage204_19_application_runner_tests COMMAND stage204_19_application_runner_tests)

add_executable(stage204_20_execution_tracing_tests
    tests/unit/stage204_20_execution_tracing_tests.cpp
)
target_link_libraries(stage204_20_execution_tracing_tests PRIVATE winios_core)
winios_set_warnings(stage204_20_execution_tracing_tests)
add_test(NAME stage204_20_execution_tracing_tests COMMAND stage204_20_execution_tracing_tests)

add_executable(stage204_21_workload_compatibility_tests
    tests/unit/stage204_21_workload_compatibility_tests.cpp
)
target_link_libraries(stage204_21_workload_compatibility_tests PRIVATE winios_core)
winios_set_warnings(stage204_21_workload_compatibility_tests)
add_test(NAME stage204_21_workload_compatibility_tests COMMAND stage204_21_workload_compatibility_tests)

add_executable(stage204_22_security_hardening_tests
    tests/unit/stage204_22_security_hardening_tests.cpp
)
target_link_libraries(stage204_22_security_hardening_tests PRIVATE winios_core)
winios_set_warnings(stage204_22_security_hardening_tests)
add_test(NAME stage204_22_security_hardening_tests COMMAND stage204_22_security_hardening_tests)

add_executable(stage204_23_e2e_workload_demos_tests
    tests/unit/stage204_23_e2e_workload_demos_tests.cpp
)
target_link_libraries(stage204_23_e2e_workload_demos_tests PRIVATE winios_core)
winios_set_warnings(stage204_23_e2e_workload_demos_tests)
add_test(NAME stage204_23_e2e_workload_demos_tests COMMAND stage204_23_e2e_workload_demos_tests)

add_executable(stage205_4_kernel_image_parser_tests
    tests/unit/stage205_4_kernel_image_parser_tests.cpp
)
target_link_libraries(stage205_4_kernel_image_parser_tests PRIVATE winios_core)
winios_set_warnings(stage205_4_kernel_image_parser_tests)
add_test(NAME stage205_4_kernel_image_parser_tests COMMAND stage205_4_kernel_image_parser_tests)

add_executable(stage205_5_kernel_memory_layout_tests
    tests/unit/stage205_5_kernel_memory_layout_tests.cpp
)
target_link_libraries(stage205_5_kernel_memory_layout_tests PRIVATE winios_core)
winios_set_warnings(stage205_5_kernel_memory_layout_tests)
add_test(NAME stage205_5_kernel_memory_layout_tests COMMAND stage205_5_kernel_memory_layout_tests)

add_executable(stage205_6_kernel_image_mapping_tests
    tests/unit/stage205_6_kernel_image_mapping_tests.cpp
)
target_link_libraries(stage205_6_kernel_image_mapping_tests PRIVATE winios_core)
winios_set_warnings(stage205_6_kernel_image_mapping_tests)
add_test(NAME stage205_6_kernel_image_mapping_tests COMMAND stage205_6_kernel_image_mapping_tests)

add_executable(stage205_7_boot_memory_descriptor_tests
    tests/unit/stage205_7_boot_memory_descriptor_tests.cpp
)
target_link_libraries(stage205_7_boot_memory_descriptor_tests PRIVATE winios_core)
winios_set_warnings(stage205_7_boot_memory_descriptor_tests)
add_test(NAME stage205_7_boot_memory_descriptor_tests COMMAND stage205_7_boot_memory_descriptor_tests)

add_executable(stage205_8_arm64_cpu_boot_state_tests
    tests/unit/stage205_8_arm64_cpu_boot_state_tests.cpp
)
target_link_libraries(stage205_8_arm64_cpu_boot_state_tests PRIVATE winios_core)
winios_set_warnings(stage205_8_arm64_cpu_boot_state_tests)
add_test(NAME stage205_8_arm64_cpu_boot_state_tests COMMAND stage205_8_arm64_cpu_boot_state_tests)

add_executable(stage205_9_device_tree_boot_tests
    tests/unit/stage205_9_device_tree_boot_tests.cpp
)
target_link_libraries(stage205_9_device_tree_boot_tests PRIVATE winios_core)
winios_set_warnings(stage205_9_device_tree_boot_tests)
add_test(NAME stage205_9_device_tree_boot_tests COMMAND stage205_9_device_tree_boot_tests)

add_executable(stage205_10_kernel_exception_vectors_tests
    tests/unit/stage205_10_kernel_exception_vectors_tests.cpp
)
target_link_libraries(stage205_10_kernel_exception_vectors_tests PRIVATE winios_core)
winios_set_warnings(stage205_10_kernel_exception_vectors_tests)
add_test(NAME stage205_10_kernel_exception_vectors_tests COMMAND stage205_10_kernel_exception_vectors_tests)

add_executable(stage205_11_timer_interrupt_boot_services_tests
    tests/unit/stage205_11_timer_interrupt_boot_services_tests.cpp
)
target_link_libraries(stage205_11_timer_interrupt_boot_services_tests PRIVATE winios_core)
winios_set_warnings(stage205_11_timer_interrupt_boot_services_tests)
add_test(NAME stage205_11_timer_interrupt_boot_services_tests COMMAND stage205_11_timer_interrupt_boot_services_tests)

add_executable(stage205_12_kernel_boot_args_tests
    tests/unit/stage205_12_kernel_boot_args_tests.cpp
)
target_link_libraries(stage205_12_kernel_boot_args_tests PRIVATE winios_core)
winios_set_warnings(stage205_12_kernel_boot_args_tests)
add_test(NAME stage205_12_kernel_boot_args_tests COMMAND stage205_12_kernel_boot_args_tests)

add_executable(stage205_13_kernel_entry_handoff_tests
    tests/unit/stage205_13_kernel_entry_handoff_tests.cpp
)
target_link_libraries(stage205_13_kernel_entry_handoff_tests PRIVATE winios_core)
winios_set_warnings(stage205_13_kernel_entry_handoff_tests)
add_test(NAME stage205_13_kernel_entry_handoff_tests COMMAND stage205_13_kernel_entry_handoff_tests)

add_executable(stage205_14_independent_kernel_fixture_tests
    tests/unit/stage205_14_independent_kernel_fixture_tests.cpp
)
target_link_libraries(stage205_14_independent_kernel_fixture_tests PRIVATE winios_core)
winios_set_warnings(stage205_14_independent_kernel_fixture_tests)
add_test(NAME stage205_14_independent_kernel_fixture_tests COMMAND stage205_14_independent_kernel_fixture_tests)

add_executable(stage205_15_kernel_instruction_coverage_tests
    tests/unit/stage205_15_kernel_instruction_coverage_tests.cpp
)
target_link_libraries(stage205_15_kernel_instruction_coverage_tests PRIVATE winios_core)
winios_set_warnings(stage205_15_kernel_instruction_coverage_tests)
add_test(NAME stage205_15_kernel_instruction_coverage_tests COMMAND stage205_15_kernel_instruction_coverage_tests)

add_executable(stage205_16_kernel_fault_recovery_tests
    tests/unit/stage205_16_kernel_fault_recovery_tests.cpp
)
target_link_libraries(stage205_16_kernel_fault_recovery_tests PRIVATE winios_core)
winios_set_warnings(stage205_16_kernel_fault_recovery_tests)
add_test(NAME stage205_16_kernel_fault_recovery_tests COMMAND stage205_16_kernel_fault_recovery_tests)

add_executable(stage205_17_early_kernel_services_tests
    tests/unit/stage205_17_early_kernel_services_tests.cpp
)
target_link_libraries(stage205_17_early_kernel_services_tests PRIVATE winios_core)
winios_set_warnings(stage205_17_early_kernel_services_tests)
add_test(NAME stage205_17_early_kernel_services_tests COMMAND stage205_17_early_kernel_services_tests)

add_executable(stage205_18_xnu_execution_attempt_tests
    tests/unit/stage205_18_xnu_execution_attempt_tests.cpp
)
target_link_libraries(stage205_18_xnu_execution_attempt_tests PRIVATE winios_core)
winios_set_warnings(stage205_18_xnu_execution_attempt_tests)
add_test(NAME stage205_18_xnu_execution_attempt_tests COMMAND stage205_18_xnu_execution_attempt_tests)

add_executable(stage205_19_xnu_early_init_compatibility_tests
    tests/unit/stage205_19_xnu_early_init_compatibility_tests.cpp
)
target_link_libraries(stage205_19_xnu_early_init_compatibility_tests PRIVATE winios_core)
winios_set_warnings(stage205_19_xnu_early_init_compatibility_tests)
add_test(NAME stage205_19_xnu_early_init_compatibility_tests COMMAND stage205_19_xnu_early_init_compatibility_tests)

add_executable(stage205_20_smp_kernel_boot_tests
    tests/unit/stage205_20_smp_kernel_boot_tests.cpp
)
target_link_libraries(stage205_20_smp_kernel_boot_tests PRIVATE winios_core)
winios_set_warnings(stage205_20_smp_kernel_boot_tests)
add_test(NAME stage205_20_smp_kernel_boot_tests COMMAND stage205_20_smp_kernel_boot_tests)

add_executable(stage205_21_kernel_boot_diagnostics_tests
    tests/unit/stage205_21_kernel_boot_diagnostics_tests.cpp
)
target_link_libraries(stage205_21_kernel_boot_diagnostics_tests PRIVATE winios_core)
winios_set_warnings(stage205_21_kernel_boot_diagnostics_tests)
add_test(NAME stage205_21_kernel_boot_diagnostics_tests COMMAND stage205_21_kernel_boot_diagnostics_tests)

add_executable(stage205_22_kernel_snapshot_replay_tests
    tests/unit/stage205_22_kernel_snapshot_replay_tests.cpp
)
target_link_libraries(stage205_22_kernel_snapshot_replay_tests PRIVATE winios_core)
winios_set_warnings(stage205_22_kernel_snapshot_replay_tests)
add_test(NAME stage205_22_kernel_snapshot_replay_tests COMMAND stage205_22_kernel_snapshot_replay_tests)

add_executable(stage205_23_boot_security_adversarial_tests
    tests/unit/stage205_23_boot_security_adversarial_tests.cpp
)
target_link_libraries(stage205_23_boot_security_adversarial_tests PRIVATE winios_core)
winios_set_warnings(stage205_23_boot_security_adversarial_tests)
add_test(NAME stage205_23_boot_security_adversarial_tests COMMAND stage205_23_boot_security_adversarial_tests)

# =============================================================================
# Campaign 207: Genuine XNU Machine-Dependent Initialization Test Suites
# =============================================================================
add_executable(stage207_7_genuine_c_entry_tests
    tests/unit/stage207_7_genuine_c_entry_tests.cpp
)
target_link_libraries(stage207_7_genuine_c_entry_tests PRIVATE winios_core)
winios_set_warnings(stage207_7_genuine_c_entry_tests)
add_test(NAME stage207_7_genuine_c_entry_tests COMMAND stage207_7_genuine_c_entry_tests)

add_executable(stage207_10_physical_memory_tests
    tests/unit/stage207_10_physical_memory_tests.cpp
)
target_link_libraries(stage207_10_physical_memory_tests PRIVATE winios_core)
winios_set_warnings(stage207_10_physical_memory_tests)
add_test(NAME stage207_10_physical_memory_tests COMMAND stage207_10_physical_memory_tests)

add_executable(stage207_11_kernel_virtual_memory_tests
    tests/unit/stage207_11_kernel_virtual_memory_tests.cpp
)
target_link_libraries(stage207_11_kernel_virtual_memory_tests PRIVATE winios_core)
winios_set_warnings(stage207_11_kernel_virtual_memory_tests)
add_test(NAME stage207_11_kernel_virtual_memory_tests COMMAND stage207_11_kernel_virtual_memory_tests)

add_executable(stage207_12_arm64_translation_tests
    tests/unit/stage207_12_arm64_translation_tests.cpp
)
target_link_libraries(stage207_12_arm64_translation_tests PRIVATE winios_core)
winios_set_warnings(stage207_12_arm64_translation_tests)
add_test(NAME stage207_12_arm64_translation_tests COMMAND stage207_12_arm64_translation_tests)

add_executable(stage207_13_cpu_feature_init_tests
    tests/unit/stage207_13_cpu_feature_init_tests.cpp
)
target_link_libraries(stage207_13_cpu_feature_init_tests PRIVATE winios_core)
winios_set_warnings(stage207_13_cpu_feature_init_tests)
add_test(NAME stage207_13_cpu_feature_init_tests COMMAND stage207_13_cpu_feature_init_tests)

add_executable(stage207_14_aic2_integration_tests
    tests/unit/stage207_14_aic2_integration_tests.cpp
)
target_link_libraries(stage207_14_aic2_integration_tests PRIVATE winios_core)
winios_set_warnings(stage207_14_aic2_integration_tests)
add_test(NAME stage207_14_aic2_integration_tests COMMAND stage207_14_aic2_integration_tests)

add_executable(stage207_15_timer_init_tests
    tests/unit/stage207_15_timer_init_tests.cpp
)
target_link_libraries(stage207_15_timer_init_tests PRIVATE winios_core)
winios_set_warnings(stage207_15_timer_init_tests)
add_test(NAME stage207_15_timer_init_tests COMMAND stage207_15_timer_init_tests)

add_executable(stage207_16_early_console_tests
    tests/unit/stage207_16_early_console_tests.cpp
)
target_link_libraries(stage207_16_early_console_tests PRIVATE winios_core)
winios_set_warnings(stage207_16_early_console_tests)
add_test(NAME stage207_16_early_console_tests COMMAND stage207_16_early_console_tests)

add_executable(stage207_17_function_call_trace_tests
    tests/unit/stage207_17_function_call_trace_tests.cpp
)
target_link_libraries(stage207_17_function_call_trace_tests PRIVATE winios_core)
winios_set_warnings(stage207_17_function_call_trace_tests)
add_test(NAME stage207_17_function_call_trace_tests COMMAND stage207_17_function_call_trace_tests)

add_executable(stage207_18_initialization_milestones_tests
    tests/unit/stage207_18_initialization_milestones_tests.cpp
)
target_link_libraries(stage207_18_initialization_milestones_tests PRIVATE winios_core)
winios_set_warnings(stage207_18_initialization_milestones_tests)
add_test(NAME stage207_18_initialization_milestones_tests COMMAND stage207_18_initialization_milestones_tests)

add_executable(stage207_19_kernel_failure_recovery_tests
    tests/unit/stage207_19_kernel_failure_recovery_tests.cpp
)
target_link_libraries(stage207_19_kernel_failure_recovery_tests PRIVATE winios_core)
winios_set_warnings(stage207_19_kernel_failure_recovery_tests)
add_test(NAME stage207_19_kernel_failure_recovery_tests COMMAND stage207_19_kernel_failure_recovery_tests)

add_executable(stage207_20_secondary_core_startup_tests
    tests/unit/stage207_20_secondary_core_startup_tests.cpp
)
target_link_libraries(stage207_20_secondary_core_startup_tests PRIVATE winios_core)
winios_set_warnings(stage207_20_secondary_core_startup_tests)
add_test(NAME stage207_20_secondary_core_startup_tests COMMAND stage207_20_secondary_core_startup_tests)

add_executable(stage207_21_kernel_atomics_scheduler_tests
    tests/unit/stage207_21_kernel_atomics_scheduler_tests.cpp
)
target_link_libraries(stage207_21_kernel_atomics_scheduler_tests PRIVATE winios_core)
winios_set_warnings(stage207_21_kernel_atomics_scheduler_tests)
add_test(NAME stage207_21_kernel_atomics_scheduler_tests COMMAND stage207_21_kernel_atomics_scheduler_tests)

add_executable(stage207_22_snapshot_replay_tests
    tests/unit/stage207_22_snapshot_replay_tests.cpp
)
target_link_libraries(stage207_22_snapshot_replay_tests PRIVATE winios_core)
winios_set_warnings(stage207_22_snapshot_replay_tests)
add_test(NAME stage207_22_snapshot_replay_tests COMMAND stage207_22_snapshot_replay_tests)

add_executable(stage207_23_adversarial_boot_tests
    tests/unit/stage207_23_adversarial_boot_tests.cpp
)
target_link_libraries(stage207_23_adversarial_boot_tests PRIVATE winios_core)
winios_set_warnings(stage207_23_adversarial_boot_tests)
add_test(NAME stage207_23_adversarial_boot_tests COMMAND stage207_23_adversarial_boot_tests)

add_executable(stage206_11_bootstrap_trace_expansion_tests
    tests/unit/stage206_11_bootstrap_trace_expansion_tests.cpp
)
target_link_libraries(stage206_11_bootstrap_trace_expansion_tests PRIVATE winios_core)
winios_set_warnings(stage206_11_bootstrap_trace_expansion_tests)
add_test(NAME stage206_11_bootstrap_trace_expansion_tests COMMAND stage206_11_bootstrap_trace_expansion_tests)

add_executable(stage206_12_bootstrap_memory_validation_tests
    tests/unit/stage206_12_bootstrap_memory_validation_tests.cpp
)
target_link_libraries(stage206_12_bootstrap_memory_validation_tests PRIVATE winios_core)
winios_set_warnings(stage206_12_bootstrap_memory_validation_tests)
add_test(NAME stage206_12_bootstrap_memory_validation_tests COMMAND stage206_12_bootstrap_memory_validation_tests)

add_executable(stage206_13_bootstrap_pagetable_execution_tests
    tests/unit/stage206_13_bootstrap_pagetable_execution_tests.cpp
)
target_link_libraries(stage206_13_bootstrap_pagetable_execution_tests PRIVATE winios_core)
winios_set_warnings(stage206_13_bootstrap_pagetable_execution_tests)
add_test(NAME stage206_13_bootstrap_pagetable_execution_tests COMMAND stage206_13_bootstrap_pagetable_execution_tests)

add_executable(stage206_14_kernel_memory_protection_tests
    tests/unit/stage206_14_kernel_memory_protection_tests.cpp
)
target_link_libraries(stage206_14_kernel_memory_protection_tests PRIVATE winios_core)
winios_set_warnings(stage206_14_kernel_memory_protection_tests)
add_test(NAME stage206_14_kernel_memory_protection_tests COMMAND stage206_14_kernel_memory_protection_tests)

add_executable(stage206_15_early_physical_allocator_tests
    tests/unit/stage206_15_early_physical_allocator_tests.cpp
)
target_link_libraries(stage206_15_early_physical_allocator_tests PRIVATE winios_core)
winios_set_warnings(stage206_15_early_physical_allocator_tests)
add_test(NAME stage206_15_early_physical_allocator_tests COMMAND stage206_15_early_physical_allocator_tests)

add_executable(stage206_16_early_console_diagnostics_tests
    tests/unit/stage206_16_early_console_diagnostics_tests.cpp
)
target_link_libraries(stage206_16_early_console_diagnostics_tests PRIVATE winios_core)
winios_set_warnings(stage206_16_early_console_diagnostics_tests)
add_test(NAME stage206_16_early_console_diagnostics_tests COMMAND stage206_16_early_console_diagnostics_tests)

add_executable(stage206_17_early_cpu_init_tests
    tests/unit/stage206_17_early_cpu_init_tests.cpp
)
target_link_libraries(stage206_17_early_cpu_init_tests PRIVATE winios_core)
winios_set_warnings(stage206_17_early_cpu_init_tests)
add_test(NAME stage206_17_early_cpu_init_tests COMMAND stage206_17_early_cpu_init_tests)

add_executable(stage206_18_early_exception_handling_tests
    tests/unit/stage206_18_early_exception_handling_tests.cpp
)
target_link_libraries(stage206_18_early_exception_handling_tests PRIVATE winios_core)
winios_set_warnings(stage206_18_early_exception_handling_tests)
add_test(NAME stage206_18_early_exception_handling_tests COMMAND stage206_18_early_exception_handling_tests)

add_executable(stage206_19_kernel_initialization_boundary_tests
    tests/unit/stage206_19_kernel_initialization_boundary_tests.cpp
)
target_link_libraries(stage206_19_kernel_initialization_boundary_tests PRIVATE winios_core)
winios_set_warnings(stage206_19_kernel_initialization_boundary_tests)
add_test(NAME stage206_19_kernel_initialization_boundary_tests COMMAND stage206_19_kernel_initialization_boundary_tests)

add_executable(stage206_20_secondary_core_audit_tests
    tests/unit/stage206_20_secondary_core_audit_tests.cpp
)
target_link_libraries(stage206_20_secondary_core_audit_tests PRIVATE winios_core)
winios_set_warnings(stage206_20_secondary_core_audit_tests)
add_test(NAME stage206_20_secondary_core_audit_tests COMMAND stage206_20_secondary_core_audit_tests)

add_executable(stage206_21_kernel_synchronization_tests
    tests/unit/stage206_21_kernel_synchronization_tests.cpp
)
target_link_libraries(stage206_21_kernel_synchronization_tests PRIVATE winios_core)
winios_set_warnings(stage206_21_kernel_synchronization_tests)
add_test(NAME stage206_21_kernel_synchronization_tests COMMAND stage206_21_kernel_synchronization_tests)

add_executable(stage206_22_snapshot_replay_completeness_tests
    tests/unit/stage206_22_snapshot_replay_completeness_tests.cpp
)
target_link_libraries(stage206_22_snapshot_replay_completeness_tests PRIVATE winios_core)
winios_set_warnings(stage206_22_snapshot_replay_completeness_tests)
add_test(NAME stage206_22_snapshot_replay_completeness_tests COMMAND stage206_22_snapshot_replay_completeness_tests)

add_executable(stage206_23_adversarial_boot_tests
    tests/unit/stage206_23_adversarial_boot_tests.cpp
)
target_link_libraries(stage206_23_adversarial_boot_tests PRIVATE winios_core)
winios_set_warnings(stage206_23_adversarial_boot_tests)
add_test(NAME stage206_23_adversarial_boot_tests COMMAND stage206_23_adversarial_boot_tests)

# --- Campaign 208 Tests ---
add_executable(stage208_5_instruction_provenance_tests
    tests/unit/stage208_5_instruction_provenance_tests.cpp
)
target_link_libraries(stage208_5_instruction_provenance_tests PRIVATE winios_core)
winios_set_warnings(stage208_5_instruction_provenance_tests)
add_test(NAME stage208_5_instruction_provenance_tests COMMAND stage208_5_instruction_provenance_tests)

add_executable(stage208_8_page_table_conformance_tests
    tests/unit/stage208_8_page_table_conformance_tests.cpp
)
target_link_libraries(stage208_8_page_table_conformance_tests PRIVATE winios_core)
winios_set_warnings(stage208_8_page_table_conformance_tests)
add_test(NAME stage208_8_page_table_conformance_tests COMMAND stage208_8_page_table_conformance_tests)

add_executable(stage208_9_real_page_table_walk_tests
    tests/unit/stage208_9_real_page_table_walk_tests.cpp
)
target_link_libraries(stage208_9_real_page_table_walk_tests PRIVATE winios_core)
winios_set_warnings(stage208_9_real_page_table_walk_tests)
add_test(NAME stage208_9_real_page_table_walk_tests COMMAND stage208_9_real_page_table_walk_tests)

add_executable(stage208_10_physical_page_allocator_tests
    tests/unit/stage208_10_physical_page_allocator_tests.cpp
)
target_link_libraries(stage208_10_physical_page_allocator_tests PRIVATE winios_core)
winios_set_warnings(stage208_10_physical_page_allocator_tests)
add_test(NAME stage208_10_physical_page_allocator_tests COMMAND stage208_10_physical_page_allocator_tests)

add_executable(stage208_11_bootstrap_vm_execution_tests
    tests/unit/stage208_11_bootstrap_vm_execution_tests.cpp
)
target_link_libraries(stage208_11_bootstrap_vm_execution_tests PRIVATE winios_core)
winios_set_warnings(stage208_11_bootstrap_vm_execution_tests)
add_test(NAME stage208_11_bootstrap_vm_execution_tests COMMAND stage208_11_bootstrap_vm_execution_tests)

add_executable(stage208_12_kernel_mapping_wx_tests
    tests/unit/stage208_12_kernel_mapping_wx_tests.cpp
)
target_link_libraries(stage208_12_kernel_mapping_wx_tests PRIVATE winios_core)
winios_set_warnings(stage208_12_kernel_mapping_wx_tests)
add_test(NAME stage208_12_kernel_mapping_wx_tests COMMAND stage208_12_kernel_mapping_wx_tests)

add_executable(stage208_13_translation_reg_tlb_tests
    tests/unit/stage208_13_translation_reg_tlb_tests.cpp
)
target_link_libraries(stage208_13_translation_reg_tlb_tests PRIVATE winios_core)
winios_set_warnings(stage208_13_translation_reg_tlb_tests)
add_test(NAME stage208_13_translation_reg_tlb_tests COMMAND stage208_13_translation_reg_tlb_tests)

add_executable(stage208_14_exception_mmu_fault_tests
    tests/unit/stage208_14_exception_mmu_fault_tests.cpp
)
target_link_libraries(stage208_14_exception_mmu_fault_tests PRIVATE winios_core)
winios_set_warnings(stage208_14_exception_mmu_fault_tests)
add_test(NAME stage208_14_exception_mmu_fault_tests COMMAND stage208_14_exception_mmu_fault_tests)

add_executable(stage208_15_aic2_conformance_tests
    tests/unit/stage208_15_aic2_conformance_tests.cpp
)
target_link_libraries(stage208_15_aic2_conformance_tests PRIVATE winios_core)
winios_set_warnings(stage208_15_aic2_conformance_tests)
add_test(NAME stage208_15_aic2_conformance_tests COMMAND stage208_15_aic2_conformance_tests)

add_executable(stage208_16_timer_interrupt_delivery_tests
    tests/unit/stage208_16_timer_interrupt_delivery_tests.cpp
)
target_link_libraries(stage208_16_timer_interrupt_delivery_tests PRIVATE winios_core)
winios_set_warnings(stage208_16_timer_interrupt_delivery_tests)
add_test(NAME stage208_16_timer_interrupt_delivery_tests COMMAND stage208_16_timer_interrupt_delivery_tests)

add_executable(stage208_17_secondary_core_truth_tests
    tests/unit/stage208_17_secondary_core_truth_tests.cpp
)
target_link_libraries(stage208_17_secondary_core_truth_tests PRIVATE winios_core)
winios_set_warnings(stage208_17_secondary_core_truth_tests)
add_test(NAME stage208_17_secondary_core_truth_tests COMMAND stage208_17_secondary_core_truth_tests)

add_executable(stage208_18_genuine_xnu_expansion_tests
    tests/unit/stage208_18_genuine_xnu_expansion_tests.cpp
)
target_link_libraries(stage208_18_genuine_xnu_expansion_tests PRIVATE winios_core)
winios_set_warnings(stage208_18_genuine_xnu_expansion_tests)
add_test(NAME stage208_18_genuine_xnu_expansion_tests COMMAND stage208_18_genuine_xnu_expansion_tests)

add_executable(stage208_19_kernel_init_state_machine_tests
    tests/unit/stage208_19_kernel_init_state_machine_tests.cpp
)
target_link_libraries(stage208_19_kernel_init_state_machine_tests PRIVATE winios_core)
winios_set_warnings(stage208_19_kernel_init_state_machine_tests)
add_test(NAME stage208_19_kernel_init_state_machine_tests COMMAND stage208_19_kernel_init_state_machine_tests)

add_executable(stage208_20_snapshot_replay_expansion_tests
    tests/unit/stage208_20_snapshot_replay_expansion_tests.cpp
)
target_link_libraries(stage208_20_snapshot_replay_expansion_tests PRIVATE winios_core)
winios_set_warnings(stage208_20_snapshot_replay_expansion_tests)
add_test(NAME stage208_20_snapshot_replay_expansion_tests COMMAND stage208_20_snapshot_replay_expansion_tests)

add_executable(stage208_21_adversarial_security_tests
    tests/unit/stage208_21_adversarial_security_tests.cpp
)
target_link_libraries(stage208_21_adversarial_security_tests PRIVATE winios_core)
winios_set_warnings(stage208_21_adversarial_security_tests)
add_test(NAME stage208_21_adversarial_security_tests COMMAND stage208_21_adversarial_security_tests)

add_executable(stage208_22_performance_instrumentation_tests
    tests/unit/stage208_22_performance_instrumentation_tests.cpp
)
target_link_libraries(stage208_22_performance_instrumentation_tests PRIVATE winios_core)
winios_set_warnings(stage208_22_performance_instrumentation_tests)
add_test(NAME stage208_22_performance_instrumentation_tests COMMAND stage208_22_performance_instrumentation_tests)

# -----------------------------------------------------------------------------
# Campaign 209: Genuine XNU VM Initialization & Physical Page Management Tests
# -----------------------------------------------------------------------------
add_executable(stage209_2_aic2_physical_mapping_tests tests/unit/stage209_2_aic2_physical_mapping_tests.cpp)
target_link_libraries(stage209_2_aic2_physical_mapping_tests PRIVATE winios_core)
winios_set_warnings(stage209_2_aic2_physical_mapping_tests)
add_test(NAME stage209_2_aic2_physical_mapping_tests COMMAND stage209_2_aic2_physical_mapping_tests)

add_executable(stage209_3_physical_memory_consistency_tests tests/unit/stage209_3_physical_memory_consistency_tests.cpp)
target_link_libraries(stage209_3_physical_memory_consistency_tests PRIVATE winios_core)
winios_set_warnings(stage209_3_physical_memory_consistency_tests)
add_test(NAME stage209_3_physical_memory_consistency_tests COMMAND stage209_3_physical_memory_consistency_tests)

add_executable(stage209_5_provenance_audit_tests tests/unit/stage209_5_provenance_audit_tests.cpp)
target_link_libraries(stage209_5_provenance_audit_tests PRIVATE winios_core)
winios_set_warnings(stage209_5_provenance_audit_tests)
add_test(NAME stage209_5_provenance_audit_tests COMMAND stage209_5_provenance_audit_tests)

add_executable(stage209_6_physical_page_metadata_tests tests/unit/stage209_6_physical_page_metadata_tests.cpp)
target_link_libraries(stage209_6_physical_page_metadata_tests PRIVATE winios_core)
winios_set_warnings(stage209_6_physical_page_metadata_tests)
add_test(NAME stage209_6_physical_page_metadata_tests COMMAND stage209_6_physical_page_metadata_tests)

add_executable(stage209_7_page_allocator_correctness_tests tests/unit/stage209_7_page_allocator_correctness_tests.cpp)
target_link_libraries(stage209_7_page_allocator_correctness_tests PRIVATE winios_core)
winios_set_warnings(stage209_7_page_allocator_correctness_tests)
add_test(NAME stage209_7_page_allocator_correctness_tests COMMAND stage209_7_page_allocator_correctness_tests)

add_executable(stage209_8_page_metadata_init_execution_tests tests/unit/stage209_8_page_metadata_init_execution_tests.cpp)
target_link_libraries(stage209_8_page_metadata_init_execution_tests PRIVATE winios_core)
winios_set_warnings(stage209_8_page_metadata_init_execution_tests)
add_test(NAME stage209_8_page_metadata_init_execution_tests COMMAND stage209_8_page_metadata_init_execution_tests)

add_executable(stage209_9_kernel_va_map_tests tests/unit/stage209_9_kernel_va_map_tests.cpp)
target_link_libraries(stage209_9_kernel_va_map_tests PRIVATE winios_core)
winios_set_warnings(stage209_9_kernel_va_map_tests)
add_test(NAME stage209_9_kernel_va_map_tests COMMAND stage209_9_kernel_va_map_tests)

add_executable(stage209_10_kernel_mapping_services_tests tests/unit/stage209_10_kernel_mapping_services_tests.cpp)
target_link_libraries(stage209_10_kernel_mapping_services_tests PRIVATE winios_core)
winios_set_warnings(stage209_10_kernel_mapping_services_tests)
add_test(NAME stage209_10_kernel_mapping_services_tests COMMAND stage209_10_kernel_mapping_services_tests)

add_executable(stage209_11_wx_memory_isolation_tests tests/unit/stage209_11_wx_memory_isolation_tests.cpp)
target_link_libraries(stage209_11_wx_memory_isolation_tests PRIVATE winios_core)
winios_set_warnings(stage209_11_wx_memory_isolation_tests)
add_test(NAME stage209_11_wx_memory_isolation_tests COMMAND stage209_11_wx_memory_isolation_tests)

add_executable(stage209_12_tlb_lifecycle_tests tests/unit/stage209_12_tlb_lifecycle_tests.cpp)
target_link_libraries(stage209_12_tlb_lifecycle_tests PRIVATE winios_core)
winios_set_warnings(stage209_12_tlb_lifecycle_tests)
add_test(NAME stage209_12_tlb_lifecycle_tests COMMAND stage209_12_tlb_lifecycle_tests)

add_executable(stage209_16_vm_fault_integration_tests tests/unit/stage209_16_vm_fault_integration_tests.cpp)
target_link_libraries(stage209_16_vm_fault_integration_tests PRIVATE winios_core)
winios_set_warnings(stage209_16_vm_fault_integration_tests)
add_test(NAME stage209_16_vm_fault_integration_tests COMMAND stage209_16_vm_fault_integration_tests)

add_executable(stage209_18_genuine_xnu_vm_expansion_tests tests/unit/stage209_18_genuine_xnu_vm_expansion_tests.cpp)
target_link_libraries(stage209_18_genuine_xnu_vm_expansion_tests PRIVATE winios_core)
winios_set_warnings(stage209_18_genuine_xnu_vm_expansion_tests)
add_test(NAME stage209_18_genuine_xnu_vm_expansion_tests COMMAND stage209_18_genuine_xnu_vm_expansion_tests)

add_executable(stage209_19_kernel_init_state_machine_tests tests/unit/stage209_19_kernel_init_state_machine_tests.cpp)
target_link_libraries(stage209_19_kernel_init_state_machine_tests PRIVATE winios_core)
winios_set_warnings(stage209_19_kernel_init_state_machine_tests)
add_test(NAME stage209_19_kernel_init_state_machine_tests COMMAND stage209_19_kernel_init_state_machine_tests)

add_executable(stage209_20_smp_per_core_vm_tests tests/unit/stage209_20_smp_per_core_vm_tests.cpp)
target_link_libraries(stage209_20_smp_per_core_vm_tests PRIVATE winios_core)
winios_set_warnings(stage209_20_smp_per_core_vm_tests)
add_test(NAME stage209_20_smp_per_core_vm_tests COMMAND stage209_20_smp_per_core_vm_tests)

add_executable(stage209_21_snapshot_replay_tests tests/unit/stage209_21_snapshot_replay_tests.cpp)
target_link_libraries(stage209_21_snapshot_replay_tests PRIVATE winios_core)
winios_set_warnings(stage209_21_snapshot_replay_tests)
add_test(NAME stage209_21_snapshot_replay_tests COMMAND stage209_21_snapshot_replay_tests)

add_executable(stage209_22_adversarial_memory_tests tests/unit/stage209_22_adversarial_memory_tests.cpp)
target_link_libraries(stage209_22_adversarial_memory_tests PRIVATE winios_core)
winios_set_warnings(stage209_22_adversarial_memory_tests)
add_test(NAME stage209_22_adversarial_memory_tests COMMAND stage209_22_adversarial_memory_tests)

add_executable(stage209_23_performance_instrumentation_tests tests/unit/stage209_23_performance_instrumentation_tests.cpp)
target_link_libraries(stage209_23_performance_instrumentation_tests PRIVATE winios_core)
winios_set_warnings(stage209_23_performance_instrumentation_tests)
add_test(NAME stage209_23_performance_instrumentation_tests COMMAND stage209_23_performance_instrumentation_tests)

# Campaign 210: Genuine XNU Kernel Initialization, Thread Scheduling & Darwin Kernel Services
add_executable(stage210_3_execution_boundary_tests tests/unit/stage210_3_execution_boundary_tests.cpp)
target_link_libraries(stage210_3_execution_boundary_tests PRIVATE winios_core)
winios_set_warnings(stage210_3_execution_boundary_tests)
add_test(NAME stage210_3_execution_boundary_tests COMMAND stage210_3_execution_boundary_tests)

add_executable(stage210_5_physical_page_metadata_tests tests/unit/stage210_5_physical_page_metadata_tests.cpp)
target_link_libraries(stage210_5_physical_page_metadata_tests PRIVATE winios_core)
winios_set_warnings(stage210_5_physical_page_metadata_tests)
add_test(NAME stage210_5_physical_page_metadata_tests COMMAND stage210_5_physical_page_metadata_tests)

add_executable(stage210_6_page_allocator_integration_tests tests/unit/stage210_6_page_allocator_integration_tests.cpp)
target_link_libraries(stage210_6_page_allocator_integration_tests PRIVATE winios_core)
winios_set_warnings(stage210_6_page_allocator_integration_tests)
add_test(NAME stage210_6_page_allocator_integration_tests COMMAND stage210_6_page_allocator_integration_tests)

add_executable(stage210_7_kernel_heap_tests tests/unit/stage210_7_kernel_heap_tests.cpp)
target_link_libraries(stage210_7_kernel_heap_tests PRIVATE winios_core)
winios_set_warnings(stage210_7_kernel_heap_tests)
add_test(NAME stage210_7_kernel_heap_tests COMMAND stage210_7_kernel_heap_tests)

add_executable(stage210_8_kernel_va_map_tests tests/unit/stage210_8_kernel_va_map_tests.cpp)
target_link_libraries(stage210_8_kernel_va_map_tests PRIVATE winios_core)
winios_set_warnings(stage210_8_kernel_va_map_tests)
add_test(NAME stage210_8_kernel_va_map_tests COMMAND stage210_8_kernel_va_map_tests)

add_executable(stage210_9_xnu_vm_map_tests tests/unit/stage210_9_xnu_vm_map_tests.cpp)
target_link_libraries(stage210_9_xnu_vm_map_tests PRIVATE winios_core)
winios_set_warnings(stage210_9_xnu_vm_map_tests)
add_test(NAME stage210_9_xnu_vm_map_tests COMMAND stage210_9_xnu_vm_map_tests)

add_executable(stage210_10_zone_allocator_tests tests/unit/stage210_10_zone_allocator_tests.cpp)
target_link_libraries(stage210_10_zone_allocator_tests PRIVATE winios_core)
winios_set_warnings(stage210_10_zone_allocator_tests)
add_test(NAME stage210_10_zone_allocator_tests COMMAND stage210_10_zone_allocator_tests)

add_executable(stage210_11_kernel_task_tests tests/unit/stage210_11_kernel_task_tests.cpp)
target_link_libraries(stage210_11_kernel_task_tests PRIVATE winios_core)
winios_set_warnings(stage210_11_kernel_task_tests)
add_test(NAME stage210_11_kernel_task_tests COMMAND stage210_11_kernel_task_tests)

add_executable(stage210_12_arm64_thread_context_tests tests/unit/stage210_12_arm64_thread_context_tests.cpp)
target_link_libraries(stage210_12_arm64_thread_context_tests PRIVATE winios_core)
winios_set_warnings(stage210_12_arm64_thread_context_tests)
add_test(NAME stage210_12_arm64_thread_context_tests COMMAND stage210_12_arm64_thread_context_tests)

add_executable(stage210_13_kernel_thread_lifecycle_tests tests/unit/stage210_13_kernel_thread_lifecycle_tests.cpp)
target_link_libraries(stage210_13_kernel_thread_lifecycle_tests PRIVATE winios_core)
winios_set_warnings(stage210_13_kernel_thread_lifecycle_tests)
add_test(NAME stage210_13_kernel_thread_lifecycle_tests COMMAND stage210_13_kernel_thread_lifecycle_tests)

add_executable(stage210_14_deterministic_scheduler_tests tests/unit/stage210_14_deterministic_scheduler_tests.cpp)
target_link_libraries(stage210_14_deterministic_scheduler_tests PRIVATE winios_core)
winios_set_warnings(stage210_14_deterministic_scheduler_tests)
add_test(NAME stage210_14_deterministic_scheduler_tests COMMAND stage210_14_deterministic_scheduler_tests)

add_executable(stage210_15_context_switch_tests tests/unit/stage210_15_context_switch_tests.cpp)
target_link_libraries(stage210_15_context_switch_tests PRIVATE winios_core)
winios_set_warnings(stage210_15_context_switch_tests)
add_test(NAME stage210_15_context_switch_tests COMMAND stage210_15_context_switch_tests)

add_executable(stage210_16_timer_preemption_tests tests/unit/stage210_16_timer_preemption_tests.cpp)
target_link_libraries(stage210_16_timer_preemption_tests PRIVATE winios_core)
winios_set_warnings(stage210_16_timer_preemption_tests)
add_test(NAME stage210_16_timer_preemption_tests COMMAND stage210_16_timer_preemption_tests)

add_executable(stage210_17_exception_interrupt_tests tests/unit/stage210_17_exception_interrupt_tests.cpp)
target_link_libraries(stage210_17_exception_interrupt_tests PRIVATE winios_core)
winios_set_warnings(stage210_17_exception_interrupt_tests)
add_test(NAME stage210_17_exception_interrupt_tests COMMAND stage210_17_exception_interrupt_tests)

add_executable(stage210_18_smp_kernel_init_tests tests/unit/stage210_18_smp_kernel_init_tests.cpp)
target_link_libraries(stage210_18_smp_kernel_init_tests PRIVATE winios_core)
winios_set_warnings(stage210_18_smp_kernel_init_tests)
add_test(NAME stage210_18_smp_kernel_init_tests COMMAND stage210_18_smp_kernel_init_tests)

add_executable(stage210_19_kernel_sync_tests tests/unit/stage210_19_kernel_sync_tests.cpp)
target_link_libraries(stage210_19_kernel_sync_tests PRIVATE winios_core)
winios_set_warnings(stage210_19_kernel_sync_tests)
add_test(NAME stage210_19_kernel_sync_tests COMMAND stage210_19_kernel_sync_tests)

add_executable(stage210_20_kernel_ipc_tests tests/unit/stage210_20_kernel_ipc_tests.cpp)
target_link_libraries(stage210_20_kernel_ipc_tests PRIVATE winios_core)
winios_set_warnings(stage210_20_kernel_ipc_tests)
add_test(NAME stage210_20_kernel_ipc_tests COMMAND stage210_20_kernel_ipc_tests)

add_executable(stage210_21_snapshot_replay_tests tests/unit/stage210_21_snapshot_replay_tests.cpp)
target_link_libraries(stage210_21_snapshot_replay_tests PRIVATE winios_core)
winios_set_warnings(stage210_21_snapshot_replay_tests)
add_test(NAME stage210_21_snapshot_replay_tests COMMAND stage210_21_snapshot_replay_tests)

add_executable(stage210_22_adversarial_security_tests tests/unit/stage210_22_adversarial_security_tests.cpp)
target_link_libraries(stage210_22_adversarial_security_tests PRIVATE winios_core)
winios_set_warnings(stage210_22_adversarial_security_tests)
add_test(NAME stage210_22_adversarial_security_tests COMMAND stage210_22_adversarial_security_tests)

add_executable(stage210_23_userspace_handoff_readiness_tests tests/unit/stage210_23_userspace_handoff_readiness_tests.cpp)
target_link_libraries(stage210_23_userspace_handoff_readiness_tests PRIVATE winios_core)
winios_set_warnings(stage210_23_userspace_handoff_readiness_tests)
add_test(NAME stage210_23_userspace_handoff_readiness_tests COMMAND stage210_23_userspace_handoff_readiness_tests)

# -----------------------------------------------------------------------------
# Campaign 211: BSD Process Initialization, Mach IPC & Userspace Mach-O Execution
# -----------------------------------------------------------------------------

add_executable(stage211_2_context_preservation_tests tests/unit/stage211_2_context_preservation_tests.cpp)
target_link_libraries(stage211_2_context_preservation_tests PRIVATE winios_core)
winios_set_warnings(stage211_2_context_preservation_tests)
add_test(NAME stage211_2_context_preservation_tests COMMAND stage211_2_context_preservation_tests)

add_executable(stage211_3_el0_privilege_tests tests/unit/stage211_3_el0_privilege_tests.cpp)
target_link_libraries(stage211_3_el0_privilege_tests PRIVATE winios_core)
winios_set_warnings(stage211_3_el0_privilege_tests)
add_test(NAME stage211_3_el0_privilege_tests COMMAND stage211_3_el0_privilege_tests)

add_executable(stage211_5_bsd_process_tests tests/unit/stage211_5_bsd_process_tests.cpp)
target_link_libraries(stage211_5_bsd_process_tests PRIVATE winios_core)
winios_set_warnings(stage211_5_bsd_process_tests)
add_test(NAME stage211_5_bsd_process_tests COMMAND stage211_5_bsd_process_tests)

add_executable(stage211_7_user_address_space_tests tests/unit/stage211_7_user_address_space_tests.cpp)
target_link_libraries(stage211_7_user_address_space_tests PRIVATE winios_core)
winios_set_warnings(stage211_7_user_address_space_tests)
add_test(NAME stage211_7_user_address_space_tests COMMAND stage211_7_user_address_space_tests)

add_executable(stage211_9_macho_user_loader_tests tests/unit/stage211_9_macho_user_loader_tests.cpp)
target_link_libraries(stage211_9_macho_user_loader_tests PRIVATE winios_core)
winios_set_warnings(stage211_9_macho_user_loader_tests)
add_test(NAME stage211_9_macho_user_loader_tests COMMAND stage211_9_macho_user_loader_tests)

add_executable(stage211_11_user_stack_tests tests/unit/stage211_11_user_stack_tests.cpp)
target_link_libraries(stage211_11_user_stack_tests PRIVATE winios_core)
winios_set_warnings(stage211_11_user_stack_tests)
add_test(NAME stage211_11_user_stack_tests COMMAND stage211_11_user_stack_tests)

add_executable(stage211_13_first_el0_execution_tests tests/unit/stage211_13_first_el0_execution_tests.cpp)
target_link_libraries(stage211_13_first_el0_execution_tests PRIVATE winios_core)
winios_set_warnings(stage211_13_first_el0_execution_tests)
add_test(NAME stage211_13_first_el0_execution_tests COMMAND stage211_13_first_el0_execution_tests)

add_executable(stage211_15_essential_syscalls_tests tests/unit/stage211_15_essential_syscalls_tests.cpp)
target_link_libraries(stage211_15_essential_syscalls_tests PRIVATE winios_core)
winios_set_warnings(stage211_15_essential_syscalls_tests)
add_test(NAME stage211_15_essential_syscalls_tests COMMAND stage211_15_essential_syscalls_tests)

add_executable(stage211_17_mach_ipc_expansion_tests tests/unit/stage211_17_mach_ipc_expansion_tests.cpp)
target_link_libraries(stage211_17_mach_ipc_expansion_tests PRIVATE winios_core)
winios_set_warnings(stage211_17_mach_ipc_expansion_tests)
add_test(NAME stage211_17_mach_ipc_expansion_tests COMMAND stage211_17_mach_ipc_expansion_tests)

add_executable(stage211_20_minimal_init_process_tests tests/unit/stage211_20_minimal_init_process_tests.cpp)
target_link_libraries(stage211_20_minimal_init_process_tests PRIVATE winios_core)
winios_set_warnings(stage211_20_minimal_init_process_tests)
add_test(NAME stage211_20_minimal_init_process_tests COMMAND stage211_20_minimal_init_process_tests)

add_executable(stage211_21_first_userspace_integration_tests tests/unit/stage211_21_first_userspace_integration_tests.cpp)
target_link_libraries(stage211_21_first_userspace_integration_tests PRIVATE winios_core)
winios_set_warnings(stage211_21_first_userspace_integration_tests)
add_test(NAME stage211_21_first_userspace_integration_tests COMMAND stage211_21_first_userspace_integration_tests)

add_executable(stage211_22_adversarial_userspace_security_tests tests/unit/stage211_22_adversarial_userspace_security_tests.cpp)
target_link_libraries(stage211_22_adversarial_userspace_security_tests PRIVATE winios_core)
winios_set_warnings(stage211_22_adversarial_userspace_security_tests)
add_test(NAME stage211_22_adversarial_userspace_security_tests COMMAND stage211_22_adversarial_userspace_security_tests)

add_executable(stage211_23_snapshot_replay_tests tests/unit/stage211_23_snapshot_replay_tests.cpp)
target_link_libraries(stage211_23_snapshot_replay_tests PRIVATE winios_core)
winios_set_warnings(stage211_23_snapshot_replay_tests)
add_test(NAME stage211_23_snapshot_replay_tests COMMAND stage211_23_snapshot_replay_tests)

# Campaign 212 Tests
add_executable(stage212_2_syscall_abi_conformance_tests tests/unit/stage212_2_syscall_abi_conformance_tests.cpp)
target_link_libraries(stage212_2_syscall_abi_conformance_tests PRIVATE winios_core)
winios_set_warnings(stage212_2_syscall_abi_conformance_tests)
add_test(NAME stage212_2_syscall_abi_conformance_tests COMMAND stage212_2_syscall_abi_conformance_tests)

add_executable(stage212_3_process_lifecycle_tests tests/unit/stage212_3_process_lifecycle_tests.cpp)
target_link_libraries(stage212_3_process_lifecycle_tests PRIVATE winios_core)
winios_set_warnings(stage212_3_process_lifecycle_tests)
add_test(NAME stage212_3_process_lifecycle_tests COMMAND stage212_3_process_lifecycle_tests)

add_executable(stage212_4_process_spawn_tests tests/unit/stage212_4_process_spawn_tests.cpp)
target_link_libraries(stage212_4_process_spawn_tests PRIVATE winios_core)
winios_set_warnings(stage212_4_process_spawn_tests)
add_test(NAME stage212_4_process_spawn_tests COMMAND stage212_4_process_spawn_tests)

add_executable(stage212_5_wait_reap_tests tests/unit/stage212_5_wait_reap_tests.cpp)
target_link_libraries(stage212_5_wait_reap_tests PRIVATE winios_core)
winios_set_warnings(stage212_5_wait_reap_tests)
add_test(NAME stage212_5_wait_reap_tests COMMAND stage212_5_wait_reap_tests)

add_executable(stage212_7_dependency_graph_tests tests/unit/stage212_7_dependency_graph_tests.cpp)
target_link_libraries(stage212_7_dependency_graph_tests PRIVATE winios_core)
winios_set_warnings(stage212_7_dependency_graph_tests)
add_test(NAME stage212_7_dependency_graph_tests COMMAND stage212_7_dependency_graph_tests)

add_executable(stage212_8_dynamic_loader_tests tests/unit/stage212_8_dynamic_loader_tests.cpp)
target_link_libraries(stage212_8_dynamic_loader_tests PRIVATE winios_core)
winios_set_warnings(stage212_8_dynamic_loader_tests)
add_test(NAME stage212_8_dynamic_loader_tests COMMAND stage212_8_dynamic_loader_tests)

add_executable(stage212_9_relocation_tests tests/unit/stage212_9_relocation_tests.cpp)
target_link_libraries(stage212_9_relocation_tests PRIVATE winios_core)
winios_set_warnings(stage212_9_relocation_tests)
add_test(NAME stage212_9_relocation_tests COMMAND stage212_9_relocation_tests)

add_executable(stage212_10_runtime_library_tests tests/unit/stage212_10_runtime_library_tests.cpp)
target_link_libraries(stage212_10_runtime_library_tests PRIVATE winios_core)
winios_set_warnings(stage212_10_runtime_library_tests)
add_test(NAME stage212_10_runtime_library_tests COMMAND stage212_10_runtime_library_tests)

add_executable(stage212_11_dynamic_startup_tests tests/unit/stage212_11_dynamic_startup_tests.cpp)
target_link_libraries(stage212_11_dynamic_startup_tests PRIVATE winios_core)
winios_set_warnings(stage212_11_dynamic_startup_tests)
add_test(NAME stage212_11_dynamic_startup_tests COMMAND stage212_11_dynamic_startup_tests)

add_executable(stage212_12_vfs_tests tests/unit/stage212_12_vfs_tests.cpp)
target_link_libraries(stage212_12_vfs_tests PRIVATE winios_core)
winios_set_warnings(stage212_12_vfs_tests)
add_test(NAME stage212_12_vfs_tests COMMAND stage212_12_vfs_tests)

add_executable(stage212_13_file_ops_tests tests/unit/stage212_13_file_ops_tests.cpp)
target_link_libraries(stage212_13_file_ops_tests PRIVATE winios_core)
winios_set_warnings(stage212_13_file_ops_tests)
add_test(NAME stage212_13_file_ops_tests COMMAND stage212_13_file_ops_tests)

add_executable(stage212_14_pipe_tests tests/unit/stage212_14_pipe_tests.cpp)
target_link_libraries(stage212_14_pipe_tests PRIVATE winios_core)
winios_set_warnings(stage212_14_pipe_tests)
add_test(NAME stage212_14_pipe_tests COMMAND stage212_14_pipe_tests)

add_executable(stage212_15_bootstrap_registry_tests tests/unit/stage212_15_bootstrap_registry_tests.cpp)
target_link_libraries(stage212_15_bootstrap_registry_tests PRIVATE winios_core)
winios_set_warnings(stage212_15_bootstrap_registry_tests)
add_test(NAME stage212_15_bootstrap_registry_tests COMMAND stage212_15_bootstrap_registry_tests)

add_executable(stage212_16_mach_ipc_tests tests/unit/stage212_16_mach_ipc_tests.cpp)
target_link_libraries(stage212_16_mach_ipc_tests PRIVATE winios_core)
winios_set_warnings(stage212_16_mach_ipc_tests)
add_test(NAME stage212_16_mach_ipc_tests COMMAND stage212_16_mach_ipc_tests)

add_executable(stage212_17_init_coordinator_tests tests/unit/stage212_17_init_coordinator_tests.cpp)
target_link_libraries(stage212_17_init_coordinator_tests PRIVATE winios_core)
winios_set_warnings(stage212_17_init_coordinator_tests)
add_test(NAME stage212_17_init_coordinator_tests COMMAND stage212_17_init_coordinator_tests)

add_executable(stage212_18_multi_process_scheduler_tests tests/unit/stage212_18_multi_process_scheduler_tests.cpp)
target_link_libraries(stage212_18_multi_process_scheduler_tests PRIVATE winios_core)
winios_set_warnings(stage212_18_multi_process_scheduler_tests)
add_test(NAME stage212_18_multi_process_scheduler_tests COMMAND stage212_18_multi_process_scheduler_tests)

add_executable(stage212_19_workload_assembly_tests tests/unit/stage212_19_workload_assembly_tests.cpp)
target_link_libraries(stage212_19_workload_assembly_tests PRIVATE winios_core)
winios_set_warnings(stage212_19_workload_assembly_tests)
add_test(NAME stage212_19_workload_assembly_tests COMMAND stage212_19_workload_assembly_tests)

add_executable(stage212_20_multi_process_e2e_tests tests/unit/stage212_20_multi_process_e2e_tests.cpp)
target_link_libraries(stage212_20_multi_process_e2e_tests PRIVATE winios_core)
winios_set_warnings(stage212_20_multi_process_e2e_tests)
add_test(NAME stage212_20_multi_process_e2e_tests COMMAND stage212_20_multi_process_e2e_tests)

add_executable(stage212_21_snapshot_replay_tests tests/unit/stage212_21_snapshot_replay_tests.cpp)
target_link_libraries(stage212_21_snapshot_replay_tests PRIVATE winios_core)
winios_set_warnings(stage212_21_snapshot_replay_tests)
add_test(NAME stage212_21_snapshot_replay_tests COMMAND stage212_21_snapshot_replay_tests)

add_executable(stage212_22_adversarial_security_tests tests/unit/stage212_22_adversarial_security_tests.cpp)
target_link_libraries(stage212_22_adversarial_security_tests PRIVATE winios_core)
winios_set_warnings(stage212_22_adversarial_security_tests)
add_test(NAME stage212_22_adversarial_security_tests COMMAND stage212_22_adversarial_security_tests)

# ============================================================================
# Campaign 213 Test Suites
# ============================================================================
add_executable(stage213_2_virtual_display_tests tests/unit/stage213_2_virtual_display_tests.cpp)
target_link_libraries(stage213_2_virtual_display_tests PRIVATE winios_core)
winios_set_warnings(stage213_2_virtual_display_tests)
add_test(NAME stage213_2_virtual_display_tests COMMAND stage213_2_virtual_display_tests)

add_executable(stage213_3_framebuffer_memory_tests tests/unit/stage213_3_framebuffer_memory_tests.cpp)
target_link_libraries(stage213_3_framebuffer_memory_tests PRIVATE winios_core)
winios_set_warnings(stage213_3_framebuffer_memory_tests)
add_test(NAME stage213_3_framebuffer_memory_tests COMMAND stage213_3_framebuffer_memory_tests)

add_executable(stage213_4_raster_primitives_tests tests/unit/stage213_4_raster_primitives_tests.cpp)
target_link_libraries(stage213_4_raster_primitives_tests PRIVATE winios_core)
winios_set_warnings(stage213_4_raster_primitives_tests)
add_test(NAME stage213_4_raster_primitives_tests COMMAND stage213_4_raster_primitives_tests)

add_executable(stage213_5_display_surface_tests tests/unit/stage213_5_display_surface_tests.cpp)
target_link_libraries(stage213_5_display_surface_tests PRIVATE winios_core)
winios_set_warnings(stage213_5_display_surface_tests)
add_test(NAME stage213_5_display_surface_tests COMMAND stage213_5_display_surface_tests)

add_executable(stage213_6_resource_accounting_tests tests/unit/stage213_6_resource_accounting_tests.cpp)
target_link_libraries(stage213_6_resource_accounting_tests PRIVATE winios_core)
winios_set_warnings(stage213_6_resource_accounting_tests)
add_test(NAME stage213_6_resource_accounting_tests COMMAND stage213_6_resource_accounting_tests)

add_executable(stage213_7_window_manager_tests tests/unit/stage213_7_window_manager_tests.cpp)
target_link_libraries(stage213_7_window_manager_tests PRIVATE winios_core)
winios_set_warnings(stage213_7_window_manager_tests)
add_test(NAME stage213_7_window_manager_tests COMMAND stage213_7_window_manager_tests)

add_executable(stage213_8_compositor_tests tests/unit/stage213_8_compositor_tests.cpp)
target_link_libraries(stage213_8_compositor_tests PRIVATE winios_core)
winios_set_warnings(stage213_8_compositor_tests)
add_test(NAME stage213_8_compositor_tests COMMAND stage213_8_compositor_tests)

add_executable(stage213_9_damage_tracking_tests tests/unit/stage213_9_damage_tracking_tests.cpp)
target_link_libraries(stage213_9_damage_tracking_tests PRIVATE winios_core)
winios_set_warnings(stage213_9_damage_tracking_tests)
add_test(NAME stage213_9_damage_tracking_tests COMMAND stage213_9_damage_tracking_tests)

add_executable(stage213_10_frame_scheduler_tests tests/unit/stage213_10_frame_scheduler_tests.cpp)
target_link_libraries(stage213_10_frame_scheduler_tests PRIVATE winios_core)
winios_set_warnings(stage213_10_frame_scheduler_tests)
add_test(NAME stage213_10_frame_scheduler_tests COMMAND stage213_10_frame_scheduler_tests)

add_executable(stage213_11_host_presentation_tests tests/unit/stage213_11_host_presentation_tests.cpp)
target_link_libraries(stage213_11_host_presentation_tests PRIVATE winios_core)
winios_set_warnings(stage213_11_host_presentation_tests)
add_test(NAME stage213_11_host_presentation_tests COMMAND stage213_11_host_presentation_tests)

add_executable(stage213_13_input_device_tests tests/unit/stage213_13_input_device_tests.cpp)
target_link_libraries(stage213_13_input_device_tests PRIVATE winios_core)
winios_set_warnings(stage213_13_input_device_tests)
add_test(NAME stage213_13_input_device_tests COMMAND stage213_13_input_device_tests)

add_executable(stage213_14_touch_queue_tests tests/unit/stage213_14_touch_queue_tests.cpp)
target_link_libraries(stage213_14_touch_queue_tests PRIVATE winios_core)
winios_set_warnings(stage213_14_touch_queue_tests)
add_test(NAME stage213_14_touch_queue_tests COMMAND stage213_14_touch_queue_tests)

add_executable(stage213_15_input_translation_tests tests/unit/stage213_15_input_translation_tests.cpp)
target_link_libraries(stage213_15_input_translation_tests PRIVATE winios_core)
winios_set_warnings(stage213_15_input_translation_tests)
add_test(NAME stage213_15_input_translation_tests COMMAND stage213_15_input_translation_tests)

add_executable(stage213_16_guest_input_api_tests tests/unit/stage213_16_guest_input_api_tests.cpp)
target_link_libraries(stage213_16_guest_input_api_tests PRIVATE winios_core)
winios_set_warnings(stage213_16_guest_input_api_tests)
add_test(NAME stage213_16_guest_input_api_tests COMMAND stage213_16_guest_input_api_tests)

add_executable(stage213_18_display_syscalls_tests tests/unit/stage213_18_display_syscalls_tests.cpp)
target_link_libraries(stage213_18_display_syscalls_tests PRIVATE winios_core)
winios_set_warnings(stage213_18_display_syscalls_tests)
add_test(NAME stage213_18_display_syscalls_tests COMMAND stage213_18_display_syscalls_tests)

add_executable(stage213_19_guest_ui_lib_tests tests/unit/stage213_19_guest_ui_lib_tests.cpp)
target_link_libraries(stage213_19_guest_ui_lib_tests PRIVATE winios_core)
winios_set_warnings(stage213_19_guest_ui_lib_tests)
add_test(NAME stage213_19_guest_ui_lib_tests COMMAND stage213_19_guest_ui_lib_tests)

add_executable(stage213_20_guest_shell_tests tests/unit/stage213_20_guest_shell_tests.cpp)
target_link_libraries(stage213_20_guest_shell_tests PRIVATE winios_core)
winios_set_warnings(stage213_20_guest_shell_tests)
add_test(NAME stage213_20_guest_shell_tests COMMAND stage213_20_guest_shell_tests)

add_executable(stage213_21_interactive_apps_tests tests/unit/stage213_21_interactive_apps_tests.cpp)
target_link_libraries(stage213_21_interactive_apps_tests PRIVATE winios_core)
winios_set_warnings(stage213_21_interactive_apps_tests)
add_test(NAME stage213_21_interactive_apps_tests COMMAND stage213_21_interactive_apps_tests)

add_executable(stage213_22_adversarial_security_tests tests/unit/stage213_22_adversarial_security_tests.cpp)
target_link_libraries(stage213_22_adversarial_security_tests PRIVATE winios_core)
winios_set_warnings(stage213_22_adversarial_security_tests)
add_test(NAME stage213_22_adversarial_security_tests COMMAND stage213_22_adversarial_security_tests)

add_executable(stage213_23_interactive_e2e_tests tests/unit/stage213_23_interactive_e2e_tests.cpp)
target_link_libraries(stage213_23_interactive_e2e_tests PRIVATE winios_core)
winios_set_warnings(stage213_23_interactive_e2e_tests)
add_test(NAME stage213_23_interactive_e2e_tests COMMAND stage213_23_interactive_e2e_tests)

# ==============================================================================
# Campaign 214 Tests
# ==============================================================================
add_executable(stage214_2_trace_correlation_tests tests/unit/stage214_2_trace_correlation_tests.cpp)
target_link_libraries(stage214_2_trace_correlation_tests PRIVATE winios_core)
winios_set_warnings(stage214_2_trace_correlation_tests)
add_test(NAME stage214_2_trace_correlation_tests COMMAND stage214_2_trace_correlation_tests)

add_executable(stage214_3_presentation_modes_tests tests/unit/stage214_3_presentation_modes_tests.cpp)
target_link_libraries(stage214_3_presentation_modes_tests PRIVATE winios_core)
winios_set_warnings(stage214_3_presentation_modes_tests)
add_test(NAME stage214_3_presentation_modes_tests COMMAND stage214_3_presentation_modes_tests)

add_executable(stage214_4_frame_accounting_tests tests/unit/stage214_4_frame_accounting_tests.cpp)
target_link_libraries(stage214_4_frame_accounting_tests PRIVATE winios_core)
winios_set_warnings(stage214_4_frame_accounting_tests)
add_test(NAME stage214_4_frame_accounting_tests COMMAND stage214_4_frame_accounting_tests)

add_executable(stage214_5_abi_boundary_tests tests/unit/stage214_5_abi_boundary_tests.cpp)
target_link_libraries(stage214_5_abi_boundary_tests PRIVATE winios_core)
winios_set_warnings(stage214_5_abi_boundary_tests)
add_test(NAME stage214_5_abi_boundary_tests COMMAND stage214_5_abi_boundary_tests)

add_executable(stage214_7_view_hierarchy_tests tests/unit/stage214_7_view_hierarchy_tests.cpp)
target_link_libraries(stage214_7_view_hierarchy_tests PRIVATE winios_core)
winios_set_warnings(stage214_7_view_hierarchy_tests)
add_test(NAME stage214_7_view_hierarchy_tests COMMAND stage214_7_view_hierarchy_tests)

add_executable(stage214_8_layout_engine_tests tests/unit/stage214_8_layout_engine_tests.cpp)
target_link_libraries(stage214_8_layout_engine_tests PRIVATE winios_core)
winios_set_warnings(stage214_8_layout_engine_tests)
add_test(NAME stage214_8_layout_engine_tests COMMAND stage214_8_layout_engine_tests)

add_executable(stage214_9_text_rendering_tests tests/unit/stage214_9_text_rendering_tests.cpp)
target_link_libraries(stage214_9_text_rendering_tests PRIVATE winios_core)
winios_set_warnings(stage214_9_text_rendering_tests)
add_test(NAME stage214_9_text_rendering_tests COMMAND stage214_9_text_rendering_tests)

add_executable(stage214_10_controls_tests tests/unit/stage214_10_controls_tests.cpp)
target_link_libraries(stage214_10_controls_tests PRIVATE winios_core)
winios_set_warnings(stage214_10_controls_tests)
add_test(NAME stage214_10_controls_tests COMMAND stage214_10_controls_tests)

add_executable(stage214_11_rendering_invalidation_tests tests/unit/stage214_11_rendering_invalidation_tests.cpp)
target_link_libraries(stage214_11_rendering_invalidation_tests PRIVATE winios_core)
winios_set_warnings(stage214_11_rendering_invalidation_tests)
add_test(NAME stage214_11_rendering_invalidation_tests COMMAND stage214_11_rendering_invalidation_tests)

add_executable(stage214_12_theme_resource_tests tests/unit/stage214_12_theme_resource_tests.cpp)
target_link_libraries(stage214_12_theme_resource_tests PRIVATE winios_core)
winios_set_warnings(stage214_12_theme_resource_tests)
add_test(NAME stage214_12_theme_resource_tests COMMAND stage214_12_theme_resource_tests)

add_executable(stage214_13_event_loop_tests tests/unit/stage214_13_event_loop_tests.cpp)
target_link_libraries(stage214_13_event_loop_tests PRIVATE winios_core)
winios_set_warnings(stage214_13_event_loop_tests)
add_test(NAME stage214_13_event_loop_tests COMMAND stage214_13_event_loop_tests)

add_executable(stage214_14_gesture_tests tests/unit/stage214_14_gesture_tests.cpp)
target_link_libraries(stage214_14_gesture_tests PRIVATE winios_core)
winios_set_warnings(stage214_14_gesture_tests)
add_test(NAME stage214_14_gesture_tests COMMAND stage214_14_gesture_tests)

add_executable(stage214_15_focus_capture_tests tests/unit/stage214_15_focus_capture_tests.cpp)
target_link_libraries(stage214_15_focus_capture_tests PRIVATE winios_core)
winios_set_warnings(stage214_15_focus_capture_tests)
add_test(NAME stage214_15_focus_capture_tests COMMAND stage214_15_focus_capture_tests)

add_executable(stage214_16_lifecycle_tests tests/unit/stage214_16_lifecycle_tests.cpp)
target_link_libraries(stage214_16_lifecycle_tests PRIVATE winios_core)
winios_set_warnings(stage214_16_lifecycle_tests)
add_test(NAME stage214_16_lifecycle_tests COMMAND stage214_16_lifecycle_tests)

add_executable(stage214_17_launch_reliability_tests tests/unit/stage214_17_launch_reliability_tests.cpp)
target_link_libraries(stage214_17_launch_reliability_tests PRIVATE winios_core)
winios_set_warnings(stage214_17_launch_reliability_tests)
add_test(NAME stage214_17_launch_reliability_tests COMMAND stage214_17_launch_reliability_tests)

add_executable(stage214_18_package_manifest_tests tests/unit/stage214_18_package_manifest_tests.cpp)
target_link_libraries(stage214_18_package_manifest_tests PRIVATE winios_core)
winios_set_warnings(stage214_18_package_manifest_tests)
add_test(NAME stage214_18_package_manifest_tests COMMAND stage214_18_package_manifest_tests)

add_executable(stage214_19_app_preferences_tests tests/unit/stage214_19_app_preferences_tests.cpp)
target_link_libraries(stage214_19_app_preferences_tests PRIVATE winios_core)
winios_set_warnings(stage214_19_app_preferences_tests)
add_test(NAME stage214_19_app_preferences_tests COMMAND stage214_19_app_preferences_tests)

add_executable(stage214_20_counter_app_tests tests/unit/stage214_20_counter_app_tests.cpp)
target_link_libraries(stage214_20_counter_app_tests PRIVATE winios_core)
winios_set_warnings(stage214_20_counter_app_tests)
add_test(NAME stage214_20_counter_app_tests COMMAND stage214_20_counter_app_tests)

add_executable(stage214_21_notes_app_tests tests/unit/stage214_21_notes_app_tests.cpp)
target_link_libraries(stage214_21_notes_app_tests PRIVATE winios_core)
winios_set_warnings(stage214_21_notes_app_tests)
add_test(NAME stage214_21_notes_app_tests COMMAND stage214_21_notes_app_tests)

add_executable(stage214_22_adversarial_security_tests tests/unit/stage214_22_adversarial_security_tests.cpp)
target_link_libraries(stage214_22_adversarial_security_tests PRIVATE winios_core)
winios_set_warnings(stage214_22_adversarial_security_tests)
add_test(NAME stage214_22_adversarial_security_tests COMMAND stage214_22_adversarial_security_tests)

add_executable(stage214_23_desktop_e2e_tests tests/unit/stage214_23_desktop_e2e_tests.cpp)
target_link_libraries(stage214_23_desktop_e2e_tests PRIVATE winios_core)
winios_set_warnings(stage214_23_desktop_e2e_tests)
add_test(NAME stage214_23_desktop_e2e_tests COMMAND stage214_23_desktop_e2e_tests)

add_executable(stage215_2_execution_provenance_tests tests/unit/stage215_2_execution_provenance_tests.cpp)
target_link_libraries(stage215_2_execution_provenance_tests PRIVATE winios_core)
winios_set_warnings(stage215_2_execution_provenance_tests)
add_test(NAME stage215_2_execution_provenance_tests COMMAND stage215_2_execution_provenance_tests)

add_executable(stage215_3_abi_hardening_tests tests/unit/stage215_3_abi_hardening_tests.cpp)
target_link_libraries(stage215_3_abi_hardening_tests PRIVATE winios_core)
winios_set_warnings(stage215_3_abi_hardening_tests)
add_test(NAME stage215_3_abi_hardening_tests COMMAND stage215_3_abi_hardening_tests)

add_executable(stage215_4_memory_validator_tests tests/unit/stage215_4_memory_validator_tests.cpp)
target_link_libraries(stage215_4_memory_validator_tests PRIVATE winios_core)
winios_set_warnings(stage215_4_memory_validator_tests)
add_test(NAME stage215_4_memory_validator_tests COMMAND stage215_4_memory_validator_tests)

add_executable(stage215_5_desktop_capture_tests tests/unit/stage215_5_desktop_capture_tests.cpp)
target_link_libraries(stage215_5_desktop_capture_tests PRIVATE winios_core)
winios_set_warnings(stage215_5_desktop_capture_tests)
add_test(NAME stage215_5_desktop_capture_tests COMMAND stage215_5_desktop_capture_tests)

add_executable(stage215_6_display_lifecycle_tests tests/unit/stage215_6_display_lifecycle_tests.cpp)
target_link_libraries(stage215_6_display_lifecycle_tests PRIVATE winios_core)
winios_set_warnings(stage215_6_display_lifecycle_tests)
add_test(NAME stage215_6_display_lifecycle_tests COMMAND stage215_6_display_lifecycle_tests)

add_executable(stage215_11_touch_gesture_tests tests/unit/stage215_11_touch_gesture_tests.cpp)
target_link_libraries(stage215_11_touch_gesture_tests PRIVATE winios_core)
winios_set_warnings(stage215_11_touch_gesture_tests)
add_test(NAME stage215_11_touch_gesture_tests COMMAND stage215_11_touch_gesture_tests)

add_executable(stage215_12_isolated_storage_tests tests/unit/stage215_12_isolated_storage_tests.cpp)
target_link_libraries(stage215_12_isolated_storage_tests PRIVATE winios_core)
winios_set_warnings(stage215_12_isolated_storage_tests)
add_test(NAME stage215_12_isolated_storage_tests COMMAND stage215_12_isolated_storage_tests)

add_executable(stage215_15_package_installer_tests tests/unit/stage215_15_package_installer_tests.cpp)
target_link_libraries(stage215_15_package_installer_tests PRIVATE winios_core)
winios_set_warnings(stage215_15_package_installer_tests)
add_test(NAME stage215_15_package_installer_tests COMMAND stage215_15_package_installer_tests)

add_executable(stage215_17_capability_clipboard_tests tests/unit/stage215_17_capability_clipboard_tests.cpp)
target_link_libraries(stage215_17_capability_clipboard_tests PRIVATE winios_core)
winios_set_warnings(stage215_17_capability_clipboard_tests)
add_test(NAME stage215_17_capability_clipboard_tests COMMAND stage215_17_capability_clipboard_tests)

add_executable(stage215_21_sample_apps_tests tests/unit/stage215_21_sample_apps_tests.cpp)
target_link_libraries(stage215_21_sample_apps_tests PRIVATE winios_core)
winios_set_warnings(stage215_21_sample_apps_tests)
add_test(NAME stage215_21_sample_apps_tests COMMAND stage215_21_sample_apps_tests)

add_executable(stage215_22_security_fuzzing_tests tests/unit/stage215_22_security_fuzzing_tests.cpp)
target_link_libraries(stage215_22_security_fuzzing_tests PRIVATE winios_core)
winios_set_warnings(stage215_22_security_fuzzing_tests)
add_test(NAME stage215_22_security_fuzzing_tests COMMAND stage215_22_security_fuzzing_tests)

add_executable(stage215_23_desktop_e2e_tests tests/unit/stage215_23_desktop_e2e_tests.cpp)
target_link_libraries(stage215_23_desktop_e2e_tests PRIVATE winios_core)
winios_set_warnings(stage215_23_desktop_e2e_tests)
add_test(NAME stage215_23_desktop_e2e_tests COMMAND stage215_23_desktop_e2e_tests)

# Campaign 216 Tests
add_executable(stage216_2_input_provenance_tests tests/unit/stage216_2_input_provenance_tests.cpp)
target_link_libraries(stage216_2_input_provenance_tests PRIVATE winios_core)
winios_set_warnings(stage216_2_input_provenance_tests)
add_test(NAME stage216_2_input_provenance_tests COMMAND stage216_2_input_provenance_tests)

add_executable(stage216_3_mouse_input_tests tests/unit/stage216_3_mouse_input_tests.cpp)
target_link_libraries(stage216_3_mouse_input_tests PRIVATE winios_core)
winios_set_warnings(stage216_3_mouse_input_tests)
add_test(NAME stage216_3_mouse_input_tests COMMAND stage216_3_mouse_input_tests)

add_executable(stage216_4_keyboard_input_tests tests/unit/stage216_4_keyboard_input_tests.cpp)
target_link_libraries(stage216_4_keyboard_input_tests PRIVATE winios_core)
winios_set_warnings(stage216_4_keyboard_input_tests)
add_test(NAME stage216_4_keyboard_input_tests COMMAND stage216_4_keyboard_input_tests)

add_executable(stage216_5_focus_capture_tests tests/unit/stage216_5_focus_capture_tests.cpp)
target_link_libraries(stage216_5_focus_capture_tests PRIVATE winios_core)
winios_set_warnings(stage216_5_focus_capture_tests)
add_test(NAME stage216_5_focus_capture_tests COMMAND stage216_5_focus_capture_tests)

add_executable(stage216_6_input_security_tests tests/unit/stage216_6_input_security_tests.cpp)
target_link_libraries(stage216_6_input_security_tests PRIVATE winios_core)
winios_set_warnings(stage216_6_input_security_tests)
add_test(NAME stage216_6_input_security_tests COMMAND stage216_6_input_security_tests)

add_executable(stage216_7_multi_window_tests tests/unit/stage216_7_multi_window_tests.cpp)
target_link_libraries(stage216_7_multi_window_tests PRIVATE winios_core)
winios_set_warnings(stage216_7_multi_window_tests)
add_test(NAME stage216_7_multi_window_tests COMMAND stage216_7_multi_window_tests)

add_executable(stage216_8_decorations_hit_test_tests tests/unit/stage216_8_decorations_hit_test_tests.cpp)
target_link_libraries(stage216_8_decorations_hit_test_tests PRIVATE winios_core)
winios_set_warnings(stage216_8_decorations_hit_test_tests)
add_test(NAME stage216_8_decorations_hit_test_tests COMMAND stage216_8_decorations_hit_test_tests)

add_executable(stage216_11_multi_window_compositor_damage_tests tests/unit/stage216_11_multi_window_compositor_damage_tests.cpp)
target_link_libraries(stage216_11_multi_window_compositor_damage_tests PRIVATE winios_core)
winios_set_warnings(stage216_11_multi_window_compositor_damage_tests)
add_test(NAME stage216_11_multi_window_compositor_damage_tests COMMAND stage216_11_multi_window_compositor_damage_tests)

add_executable(stage216_13_window_animator_tests tests/unit/stage216_13_window_animator_tests.cpp)
target_link_libraries(stage216_13_window_animator_tests PRIVATE winios_core)
winios_set_warnings(stage216_13_window_animator_tests)
add_test(NAME stage216_13_window_animator_tests COMMAND stage216_13_window_animator_tests)

add_executable(stage216_14_renderer_tests tests/unit/stage216_14_renderer_tests.cpp)
target_link_libraries(stage216_14_renderer_tests PRIVATE winios_core)
winios_set_warnings(stage216_14_renderer_tests)
add_test(NAME stage216_14_renderer_tests COMMAND stage216_14_renderer_tests)

add_executable(stage216_19_abi_v11_tests tests/unit/stage216_19_abi_v11_tests.cpp)
target_link_libraries(stage216_19_abi_v11_tests PRIVATE winios_core)
winios_set_warnings(stage216_19_abi_v11_tests)
add_test(NAME stage216_19_abi_v11_tests COMMAND stage216_19_abi_v11_tests)

add_executable(stage216_21_multi_window_app_tests tests/unit/stage216_21_multi_window_app_tests.cpp)
target_link_libraries(stage216_21_multi_window_app_tests PRIVATE winios_core)
winios_set_warnings(stage216_21_multi_window_app_tests)
add_test(NAME stage216_21_multi_window_app_tests COMMAND stage216_21_multi_window_app_tests)

add_executable(stage216_22_guest_event_services_tests tests/unit/stage216_22_guest_event_services_tests.cpp)
target_link_libraries(stage216_22_guest_event_services_tests PRIVATE winios_core)
winios_set_warnings(stage216_22_guest_event_services_tests)
add_test(NAME stage216_22_guest_event_services_tests COMMAND stage216_22_guest_event_services_tests)

add_executable(stage216_23_desktop_e2e_tests tests/unit/stage216_23_desktop_e2e_tests.cpp)
target_link_libraries(stage216_23_desktop_e2e_tests PRIVATE winios_core)
winios_set_warnings(stage216_23_desktop_e2e_tests)
add_test(NAME stage216_23_desktop_e2e_tests COMMAND stage216_23_desktop_e2e_tests)

# Campaign 217 Tests (Guest Application Runtime & Developer SDK)
add_executable(stage217_2_contract_tests tests/unit/stage217_2_contract_tests.cpp)
target_link_libraries(stage217_2_contract_tests PRIVATE winios_core)
winios_set_warnings(stage217_2_contract_tests)
add_test(NAME stage217_2_contract_tests COMMAND stage217_2_contract_tests)

add_executable(stage217_5_allocator_tests tests/unit/stage217_5_allocator_tests.cpp)
target_link_libraries(stage217_5_allocator_tests PRIVATE winios_core)
winios_set_warnings(stage217_5_allocator_tests)
add_test(NAME stage217_5_allocator_tests COMMAND stage217_5_allocator_tests)

add_executable(stage217_7_storage_tests tests/unit/stage217_7_storage_tests.cpp)
target_link_libraries(stage217_7_storage_tests PRIVATE winios_core)
winios_set_warnings(stage217_7_storage_tests)
add_test(NAME stage217_7_storage_tests COMMAND stage217_7_storage_tests)

add_executable(stage217_8_event_ipc_tests tests/unit/stage217_8_event_ipc_tests.cpp)
target_link_libraries(stage217_8_event_ipc_tests PRIVATE winios_core)
winios_set_warnings(stage217_8_event_ipc_tests)
add_test(NAME stage217_8_event_ipc_tests COMMAND stage217_8_event_ipc_tests)

add_executable(stage217_12_resources_ui_tests tests/unit/stage217_12_resources_ui_tests.cpp)
target_link_libraries(stage217_12_resources_ui_tests PRIVATE winios_core)
winios_set_warnings(stage217_12_resources_ui_tests)
add_test(NAME stage217_12_resources_ui_tests COMMAND stage217_12_resources_ui_tests)

add_executable(stage217_19_sdk_apps_tests tests/unit/stage217_19_sdk_apps_tests.cpp)
target_link_libraries(stage217_19_sdk_apps_tests PRIVATE winios_core)
winios_set_warnings(stage217_19_sdk_apps_tests)
add_test(NAME stage217_19_sdk_apps_tests COMMAND stage217_19_sdk_apps_tests)

add_executable(stage217_23_developer_e2e_tests tests/unit/stage217_23_developer_e2e_tests.cpp)
target_link_libraries(stage217_23_developer_e2e_tests PRIVATE winios_core)
winios_set_warnings(stage217_23_developer_e2e_tests)
add_test(NAME stage217_23_developer_e2e_tests COMMAND stage217_23_developer_e2e_tests)

# Campaign 218 Tests (Genuine ARM64 Guest Execution & Mach-O Conformance)
add_executable(stage218_2_boundary_tests tests/unit/stage218_2_boundary_tests.cpp)
target_link_libraries(stage218_2_boundary_tests PRIVATE winios_core)
winios_set_warnings(stage218_2_boundary_tests)
add_test(NAME stage218_2_boundary_tests COMMAND stage218_2_boundary_tests)

add_executable(stage218_4_macho_hardening_tests tests/unit/stage218_4_macho_hardening_tests.cpp)
target_link_libraries(stage218_4_macho_hardening_tests PRIVATE winios_core)
winios_set_warnings(stage218_4_macho_hardening_tests)
add_test(NAME stage218_4_macho_hardening_tests COMMAND stage218_4_macho_hardening_tests)

add_executable(stage218_5_segment_permissions_tests tests/unit/stage218_5_segment_permissions_tests.cpp)
target_link_libraries(stage218_5_segment_permissions_tests PRIVATE winios_core)
winios_set_warnings(stage218_5_segment_permissions_tests)
add_test(NAME stage218_5_segment_permissions_tests COMMAND stage218_5_segment_permissions_tests)

add_executable(stage218_6_relocation_tests tests/unit/stage218_6_relocation_tests.cpp)
target_link_libraries(stage218_6_relocation_tests PRIVATE winios_core)
winios_set_warnings(stage218_6_relocation_tests)
add_test(NAME stage218_6_relocation_tests COMMAND stage218_6_relocation_tests)

add_executable(stage218_7_abi_v12_startup_tests tests/unit/stage218_7_abi_v12_startup_tests.cpp)
target_link_libraries(stage218_7_abi_v12_startup_tests PRIVATE winios_core)
winios_set_warnings(stage218_7_abi_v12_startup_tests)
add_test(NAME stage218_7_abi_v12_startup_tests COMMAND stage218_7_abi_v12_startup_tests)

add_executable(stage218_8_arm64_execution_tests tests/unit/stage218_8_arm64_execution_tests.cpp)
target_link_libraries(stage218_8_arm64_execution_tests PRIVATE winios_core)
winios_set_warnings(stage218_8_arm64_execution_tests)
add_test(NAME stage218_8_arm64_execution_tests COMMAND stage218_8_arm64_execution_tests)

add_executable(stage218_14_syscall_isolation_tests tests/unit/stage218_14_syscall_isolation_tests.cpp)
target_link_libraries(stage218_14_syscall_isolation_tests PRIVATE winios_core)
winios_set_warnings(stage218_14_syscall_isolation_tests)
add_test(NAME stage218_14_syscall_isolation_tests COMMAND stage218_14_syscall_isolation_tests)

add_executable(stage218_22_native_guest_e2e_tests tests/unit/stage218_22_native_guest_e2e_tests.cpp)
target_link_libraries(stage218_22_native_guest_e2e_tests PRIVATE winios_core)
winios_set_warnings(stage218_22_native_guest_e2e_tests)
add_test(NAME stage218_22_native_guest_e2e_tests COMMAND stage218_22_native_guest_e2e_tests)

add_executable(stage218_23_adversarial_tests tests/unit/stage218_23_adversarial_tests.cpp)
target_link_libraries(stage218_23_adversarial_tests PRIVATE winios_core)
winios_set_warnings(stage218_23_adversarial_tests)
add_test(NAME stage218_23_adversarial_tests COMMAND stage218_23_adversarial_tests)

# Campaign 219 Stage Tests
add_executable(stage219_3_address_space_isolation_tests tests/unit/stage219_3_address_space_isolation_tests.cpp)
target_link_libraries(stage219_3_address_space_isolation_tests PRIVATE winios_core)
winios_set_warnings(stage219_3_address_space_isolation_tests)
add_test(NAME stage219_3_address_space_isolation_tests COMMAND stage219_3_address_space_isolation_tests)

add_executable(stage219_5_thread_context_tests tests/unit/stage219_5_thread_context_tests.cpp)
target_link_libraries(stage219_5_thread_context_tests PRIVATE winios_core)
winios_set_warnings(stage219_5_thread_context_tests)
add_test(NAME stage219_5_thread_context_tests COMMAND stage219_5_thread_context_tests)

add_executable(stage219_8_scheduler_execution_tests tests/unit/stage219_8_scheduler_execution_tests.cpp)
target_link_libraries(stage219_8_scheduler_execution_tests PRIVATE winios_core)
winios_set_warnings(stage219_8_scheduler_execution_tests)
add_test(NAME stage219_8_scheduler_execution_tests COMMAND stage219_8_scheduler_execution_tests)

add_executable(stage219_10_synchronization_tests tests/unit/stage219_10_synchronization_tests.cpp)
target_link_libraries(stage219_10_synchronization_tests PRIVATE winios_core)
winios_set_warnings(stage219_10_synchronization_tests)
add_test(NAME stage219_10_synchronization_tests COMMAND stage219_10_synchronization_tests)

add_executable(stage219_11_multi_thread_guest_workload_tests tests/unit/stage219_11_multi_thread_guest_workload_tests.cpp)
target_link_libraries(stage219_11_multi_thread_guest_workload_tests PRIVATE winios_core)
winios_set_warnings(stage219_11_multi_thread_guest_workload_tests)
add_test(NAME stage219_11_multi_thread_guest_workload_tests COMMAND stage219_11_multi_thread_guest_workload_tests)

add_executable(stage219_13_vfs_fd_tests tests/unit/stage219_13_vfs_fd_tests.cpp)
target_link_libraries(stage219_13_vfs_fd_tests PRIVATE winios_core)
winios_set_warnings(stage219_13_vfs_fd_tests)
add_test(NAME stage219_13_vfs_fd_tests COMMAND stage219_13_vfs_fd_tests)

add_executable(stage219_14_pipe_ipc_tests tests/unit/stage219_14_pipe_ipc_tests.cpp)
target_link_libraries(stage219_14_pipe_ipc_tests PRIVATE winios_core)
winios_set_warnings(stage219_14_pipe_ipc_tests)
add_test(NAME stage219_14_pipe_ipc_tests COMMAND stage219_14_pipe_ipc_tests)

add_executable(stage219_15_multi_process_execution_tests tests/unit/stage219_15_multi_process_execution_tests.cpp)
target_link_libraries(stage219_15_multi_process_execution_tests PRIVATE winios_core)
winios_set_warnings(stage219_15_multi_process_execution_tests)
add_test(NAME stage219_15_multi_process_execution_tests COMMAND stage219_15_multi_process_execution_tests)

add_executable(stage219_17_msg_trap_tests tests/unit/stage219_17_msg_trap_tests.cpp)
target_link_libraries(stage219_17_msg_trap_tests PRIVATE winios_core)
winios_set_warnings(stage219_17_msg_trap_tests)
add_test(NAME stage219_17_msg_trap_tests COMMAND stage219_17_msg_trap_tests)

add_executable(stage219_18_service_manager_tests tests/unit/stage219_18_service_manager_tests.cpp)
target_link_libraries(stage219_18_service_manager_tests PRIVATE winios_core)
winios_set_warnings(stage219_18_service_manager_tests)
add_test(NAME stage219_18_service_manager_tests COMMAND stage219_18_service_manager_tests)

add_executable(stage219_20_dynamic_loader_tests tests/unit/stage219_20_dynamic_loader_tests.cpp)
target_link_libraries(stage219_20_dynamic_loader_tests PRIVATE winios_core)
winios_set_warnings(stage219_20_dynamic_loader_tests)
add_test(NAME stage219_20_dynamic_loader_tests COMMAND stage219_20_dynamic_loader_tests)

add_executable(stage219_22_multi_process_e2e_tests tests/unit/stage219_22_multi_process_e2e_tests.cpp)
target_link_libraries(stage219_22_multi_process_e2e_tests PRIVATE winios_core)
winios_set_warnings(stage219_22_multi_process_e2e_tests)
add_test(NAME stage219_22_multi_process_e2e_tests COMMAND stage219_22_multi_process_e2e_tests)

add_executable(stage219_23_adversarial_tests tests/unit/stage219_23_adversarial_tests.cpp)
target_link_libraries(stage219_23_adversarial_tests PRIVATE winios_core)
winios_set_warnings(stage219_23_adversarial_tests)
add_test(NAME stage219_23_adversarial_tests COMMAND stage219_23_adversarial_tests)

# Campaign 220 Stage Tests
add_executable(stage220_2_execution_provenance_tests tests/unit/stage220_2_execution_provenance_tests.cpp)
target_link_libraries(stage220_2_execution_provenance_tests PRIVATE winios_core)
winios_set_warnings(stage220_2_execution_provenance_tests)
add_test(NAME stage220_2_execution_provenance_tests COMMAND stage220_2_execution_provenance_tests)

add_executable(stage220_3_address_space_ownership_tests tests/unit/stage220_3_address_space_ownership_tests.cpp)
target_link_libraries(stage220_3_address_space_ownership_tests PRIVATE winios_core)
winios_set_warnings(stage220_3_address_space_ownership_tests)
add_test(NAME stage220_3_address_space_ownership_tests COMMAND stage220_3_address_space_ownership_tests)

add_executable(stage220_4_mmu_tlb_asid_tests tests/unit/stage220_4_mmu_tlb_asid_tests.cpp)
target_link_libraries(stage220_4_mmu_tlb_asid_tests PRIVATE winios_core)
winios_set_warnings(stage220_4_mmu_tlb_asid_tests)
add_test(NAME stage220_4_mmu_tlb_asid_tests COMMAND stage220_4_mmu_tlb_asid_tests)

add_executable(stage220_5_thread_context_completeness_tests tests/unit/stage220_5_thread_context_completeness_tests.cpp)
target_link_libraries(stage220_5_thread_context_completeness_tests PRIVATE winios_core)
winios_set_warnings(stage220_5_thread_context_completeness_tests)
add_test(NAME stage220_5_thread_context_completeness_tests COMMAND stage220_5_thread_context_completeness_tests)

add_executable(stage220_6_guest_thread_execution_tests tests/unit/stage220_6_guest_thread_execution_tests.cpp)
target_link_libraries(stage220_6_guest_thread_execution_tests PRIVATE winios_core)
winios_set_warnings(stage220_6_guest_thread_execution_tests)
add_test(NAME stage220_6_guest_thread_execution_tests COMMAND stage220_6_guest_thread_execution_tests)

add_executable(stage220_7_scheduler_fairness_tests tests/unit/stage220_7_scheduler_fairness_tests.cpp)
target_link_libraries(stage220_7_scheduler_fairness_tests PRIVATE winios_core)
winios_set_warnings(stage220_7_scheduler_fairness_tests)
add_test(NAME stage220_7_scheduler_fairness_tests COMMAND stage220_7_scheduler_fairness_tests)

add_executable(stage220_8_context_switch_integrity_tests tests/unit/stage220_8_context_switch_integrity_tests.cpp)
target_link_libraries(stage220_8_context_switch_integrity_tests PRIVATE winios_core)
winios_set_warnings(stage220_8_context_switch_integrity_tests)
add_test(NAME stage220_8_context_switch_integrity_tests COMMAND stage220_8_context_switch_integrity_tests)

add_executable(stage220_9_synchronization_tests tests/unit/stage220_9_synchronization_tests.cpp)
target_link_libraries(stage220_9_synchronization_tests PRIVATE winios_core)
winios_set_warnings(stage220_9_synchronization_tests)
add_test(NAME stage220_9_synchronization_tests COMMAND stage220_9_synchronization_tests)

add_executable(stage220_10_thread_lifecycle_tests tests/unit/stage220_10_thread_lifecycle_tests.cpp)
target_link_libraries(stage220_10_thread_lifecycle_tests PRIVATE winios_core)
winios_set_warnings(stage220_10_thread_lifecycle_tests)
add_test(NAME stage220_10_thread_lifecycle_tests COMMAND stage220_10_thread_lifecycle_tests)

add_executable(stage220_11_process_lifecycle_tests tests/unit/stage220_11_process_lifecycle_tests.cpp)
target_link_libraries(stage220_11_process_lifecycle_tests PRIVATE winios_core)
winios_set_warnings(stage220_11_process_lifecycle_tests)
add_test(NAME stage220_11_process_lifecycle_tests COMMAND stage220_11_process_lifecycle_tests)

add_executable(stage220_13_syscall_hardening_tests tests/unit/stage220_13_syscall_hardening_tests.cpp)
target_link_libraries(stage220_13_syscall_hardening_tests PRIVATE winios_core)
winios_set_warnings(stage220_13_syscall_hardening_tests)
add_test(NAME stage220_13_syscall_hardening_tests COMMAND stage220_13_syscall_hardening_tests)

add_executable(stage220_14_vfs_fd_tests tests/unit/stage220_14_vfs_fd_tests.cpp)
target_link_libraries(stage220_14_vfs_fd_tests PRIVATE winios_core)
winios_set_warnings(stage220_14_vfs_fd_tests)
add_test(NAME stage220_14_vfs_fd_tests COMMAND stage220_14_vfs_fd_tests)

add_executable(stage220_15_pipe_ipc_tests tests/unit/stage220_15_pipe_ipc_tests.cpp)
target_link_libraries(stage220_15_pipe_ipc_tests PRIVATE winios_core)
winios_set_warnings(stage220_15_pipe_ipc_tests)
add_test(NAME stage220_15_pipe_ipc_tests COMMAND stage220_15_pipe_ipc_tests)

add_executable(stage220_16_msg_trap_tests tests/unit/stage220_16_msg_trap_tests.cpp)
target_link_libraries(stage220_16_msg_trap_tests PRIVATE winios_core)
winios_set_warnings(stage220_16_msg_trap_tests)
add_test(NAME stage220_16_msg_trap_tests COMMAND stage220_16_msg_trap_tests)

add_executable(stage220_17_service_manager_tests tests/unit/stage220_17_service_manager_tests.cpp)
target_link_libraries(stage220_17_service_manager_tests PRIVATE winios_core)
winios_set_warnings(stage220_17_service_manager_tests)
add_test(NAME stage220_17_service_manager_tests COMMAND stage220_17_service_manager_tests)

add_executable(stage220_19_dynamic_loader_tests tests/unit/stage220_19_dynamic_loader_tests.cpp)
target_link_libraries(stage220_19_dynamic_loader_tests PRIVATE winios_core)
winios_set_warnings(stage220_19_dynamic_loader_tests)
add_test(NAME stage220_19_dynamic_loader_tests COMMAND stage220_19_dynamic_loader_tests)

add_executable(stage220_20_multi_process_tests tests/unit/stage220_20_multi_process_tests.cpp)
target_link_libraries(stage220_20_multi_process_tests PRIVATE winios_core)
winios_set_warnings(stage220_20_multi_process_tests)
add_test(NAME stage220_20_multi_process_tests COMMAND stage220_20_multi_process_tests)

add_executable(stage220_21_multi_thread_tests tests/unit/stage220_21_multi_thread_tests.cpp)
target_link_libraries(stage220_21_multi_thread_tests PRIVATE winios_core)
winios_set_warnings(stage220_21_multi_thread_tests)
add_test(NAME stage220_21_multi_thread_tests COMMAND stage220_21_multi_thread_tests)

add_executable(stage220_22_integrated_e2e_tests tests/unit/stage220_22_integrated_e2e_tests.cpp)
target_link_libraries(stage220_22_integrated_e2e_tests PRIVATE winios_core)
winios_set_warnings(stage220_22_integrated_e2e_tests)
add_test(NAME stage220_22_integrated_e2e_tests COMMAND stage220_22_integrated_e2e_tests)

add_executable(stage220_23_adversarial_tests tests/unit/stage220_23_adversarial_tests.cpp)
target_link_libraries(stage220_23_adversarial_tests PRIVATE winios_core)
winios_set_warnings(stage220_23_adversarial_tests)
add_test(NAME stage220_23_adversarial_tests COMMAND stage220_23_adversarial_tests)

# Campaign 221 Stage Tests
add_executable(stage221_2_startup_contract_tests tests/unit/stage221_2_startup_contract_tests.cpp)
target_link_libraries(stage221_2_startup_contract_tests PRIVATE winios_core)
winios_set_warnings(stage221_2_startup_contract_tests)
add_test(NAME stage221_2_startup_contract_tests COMMAND stage221_2_startup_contract_tests)

set_source_files_properties(guest-sdk/lib/winios_runtime.c PROPERTIES LANGUAGE CXX)
add_executable(stage221_4_freestanding_runtime_tests
    tests/unit/stage221_4_freestanding_runtime_tests.cpp
    guest-sdk/lib/winios_runtime.c
)
target_include_directories(stage221_4_freestanding_runtime_tests PRIVATE guest-sdk/include)
target_link_libraries(stage221_4_freestanding_runtime_tests PRIVATE winios_core)
winios_set_warnings(stage221_4_freestanding_runtime_tests)
add_test(NAME stage221_4_freestanding_runtime_tests COMMAND stage221_4_freestanding_runtime_tests)

add_executable(stage221_9_persistent_storage_tests tests/unit/stage221_9_persistent_storage_tests.cpp)
target_link_libraries(stage221_9_persistent_storage_tests PRIVATE winios_core)
winios_set_warnings(stage221_9_persistent_storage_tests)
add_test(NAME stage221_9_persistent_storage_tests COMMAND stage221_9_persistent_storage_tests)

add_executable(stage221_10_capability_sandbox_tests tests/unit/stage221_10_capability_sandbox_tests.cpp)
target_link_libraries(stage221_10_capability_sandbox_tests PRIVATE winios_core)
winios_set_warnings(stage221_10_capability_sandbox_tests)
add_test(NAME stage221_10_capability_sandbox_tests COMMAND stage221_10_capability_sandbox_tests)

add_executable(stage221_16_package_v2_tests tests/unit/stage221_16_package_v2_tests.cpp)
target_link_libraries(stage221_16_package_v2_tests PRIVATE winios_core)
winios_set_warnings(stage221_16_package_v2_tests)
add_test(NAME stage221_16_package_v2_tests COMMAND stage221_16_package_v2_tests)

add_executable(stage221_17_package_installer_tests tests/unit/stage221_17_package_installer_tests.cpp)
target_link_libraries(stage221_17_package_installer_tests PRIVATE winios_core)
winios_set_warnings(stage221_17_package_installer_tests)
add_test(NAME stage221_17_package_installer_tests COMMAND stage221_17_package_installer_tests)

add_executable(stage221_20_runtime_explorer_tests tests/unit/stage221_20_runtime_explorer_tests.cpp)
target_link_libraries(stage221_20_runtime_explorer_tests PRIVATE winios_core)
winios_set_warnings(stage221_20_runtime_explorer_tests)
add_test(NAME stage221_20_runtime_explorer_tests COMMAND stage221_20_runtime_explorer_tests)

add_executable(stage221_21_notes_app_tests tests/unit/stage221_21_notes_app_tests.cpp)
target_link_libraries(stage221_21_notes_app_tests PRIVATE winios_core)
winios_set_warnings(stage221_21_notes_app_tests)
add_test(NAME stage221_21_notes_app_tests COMMAND stage221_21_notes_app_tests)

add_executable(stage221_22_process_monitor_tests tests/unit/stage221_22_process_monitor_tests.cpp)
target_link_libraries(stage221_22_process_monitor_tests PRIVATE winios_core)
winios_set_warnings(stage221_22_process_monitor_tests)
add_test(NAME stage221_22_process_monitor_tests COMMAND stage221_22_process_monitor_tests)

add_executable(stage221_23_adversarial_tests tests/unit/stage221_23_adversarial_tests.cpp)
target_link_libraries(stage221_23_adversarial_tests PRIVATE winios_core)
winios_set_warnings(stage221_23_adversarial_tests)
add_test(NAME stage221_23_adversarial_tests COMMAND stage221_23_adversarial_tests)

# -----------------------------------------------------------------------------
# Campaign 222: Interactive Native ARM64 Application Environment
# -----------------------------------------------------------------------------
add_executable(stage222_3_guest_window_api_tests
    tests/unit/stage222_3_guest_window_api_tests.cpp
)
target_include_directories(stage222_3_guest_window_api_tests PRIVATE guest-sdk/include)
target_link_libraries(stage222_3_guest_window_api_tests PRIVATE winios_core)
winios_set_warnings(stage222_3_guest_window_api_tests)
add_test(NAME stage222_3_guest_window_api_tests COMMAND stage222_3_guest_window_api_tests)

add_executable(stage222_4_window_server_tests
    tests/unit/stage222_4_window_server_tests.cpp
)
target_include_directories(stage222_4_window_server_tests PRIVATE guest-sdk/include)
target_link_libraries(stage222_4_window_server_tests PRIVATE winios_core)
winios_set_warnings(stage222_4_window_server_tests)
add_test(NAME stage222_4_window_server_tests COMMAND stage222_4_window_server_tests)

add_executable(stage222_5_guest_surface_tests
    tests/unit/stage222_5_guest_surface_tests.cpp
)
target_include_directories(stage222_5_guest_surface_tests PRIVATE guest-sdk/include)
target_link_libraries(stage222_5_guest_surface_tests PRIVATE winios_core)
winios_set_warnings(stage222_5_guest_surface_tests)
add_test(NAME stage222_5_guest_surface_tests COMMAND stage222_5_guest_surface_tests)

add_executable(stage222_6_drawing_runtime_tests
    tests/unit/stage222_6_drawing_runtime_tests.cpp
    guest-sdk/lib/winios_runtime.c
)
target_compile_definitions(stage222_6_drawing_runtime_tests PRIVATE WINIOS_HOST_TEST_OVERRIDE=1)
target_include_directories(stage222_6_drawing_runtime_tests PRIVATE guest-sdk/include)
target_link_libraries(stage222_6_drawing_runtime_tests PRIVATE winios_core)
winios_set_warnings(stage222_6_drawing_runtime_tests)
add_test(NAME stage222_6_drawing_runtime_tests COMMAND stage222_6_drawing_runtime_tests)

add_executable(stage222_7_event_queue_tests
    tests/unit/stage222_7_event_queue_tests.cpp
)
target_include_directories(stage222_7_event_queue_tests PRIVATE guest-sdk/include)
target_link_libraries(stage222_7_event_queue_tests PRIVATE winios_core)
winios_set_warnings(stage222_7_event_queue_tests)
add_test(NAME stage222_7_event_queue_tests COMMAND stage222_7_event_queue_tests)

add_executable(stage222_8_input_provenance_tests
    tests/unit/stage222_8_input_provenance_tests.cpp
)
target_include_directories(stage222_8_input_provenance_tests PRIVATE guest-sdk/include)
target_link_libraries(stage222_8_input_provenance_tests PRIVATE winios_core)
winios_set_warnings(stage222_8_input_provenance_tests)
add_test(NAME stage222_8_input_provenance_tests COMMAND stage222_8_input_provenance_tests)

add_executable(stage222_10_window_lifecycle_tests
    tests/unit/stage222_10_window_lifecycle_tests.cpp
)
target_include_directories(stage222_10_window_lifecycle_tests PRIVATE guest-sdk/include)
target_link_libraries(stage222_10_window_lifecycle_tests PRIVATE winios_core)
winios_set_warnings(stage222_10_window_lifecycle_tests)
add_test(NAME stage222_10_window_lifecycle_tests COMMAND stage222_10_window_lifecycle_tests)

add_executable(stage222_11_compositor_tests
    tests/unit/stage222_11_compositor_tests.cpp
)
target_include_directories(stage222_11_compositor_tests PRIVATE guest-sdk/include)
target_link_libraries(stage222_11_compositor_tests PRIVATE winios_core)
winios_set_warnings(stage222_11_compositor_tests)
add_test(NAME stage222_11_compositor_tests COMMAND stage222_11_compositor_tests)

add_executable(stage222_13_ui_toolkit_tests
    tests/unit/stage222_13_ui_toolkit_tests.cpp
    guest-sdk/lib/winios_runtime.c
)
target_compile_definitions(stage222_13_ui_toolkit_tests PRIVATE WINIOS_HOST_TEST_OVERRIDE=1)
target_include_directories(stage222_13_ui_toolkit_tests PRIVATE guest-sdk/include)
target_link_libraries(stage222_13_ui_toolkit_tests PRIVATE winios_core)
winios_set_warnings(stage222_13_ui_toolkit_tests)
add_test(NAME stage222_13_ui_toolkit_tests COMMAND stage222_13_ui_toolkit_tests)

add_executable(stage222_15_timer_scheduler_tests
    tests/unit/stage222_15_timer_scheduler_tests.cpp
)
target_include_directories(stage222_15_timer_scheduler_tests PRIVATE guest-sdk/include)
target_link_libraries(stage222_15_timer_scheduler_tests PRIVATE winios_core)
winios_set_warnings(stage222_15_timer_scheduler_tests)
add_test(NAME stage222_15_timer_scheduler_tests COMMAND stage222_15_timer_scheduler_tests)

add_executable(stage222_17_app_supervisor_tests
    tests/unit/stage222_17_app_supervisor_tests.cpp
)
target_include_directories(stage222_17_app_supervisor_tests PRIVATE guest-sdk/include)
target_link_libraries(stage222_17_app_supervisor_tests PRIVATE winios_core)
winios_set_warnings(stage222_17_app_supervisor_tests)
add_test(NAME stage222_17_app_supervisor_tests COMMAND stage222_17_app_supervisor_tests)

add_executable(stage222_20_interactive_notes_tests
    tests/unit/stage222_20_interactive_notes_tests.cpp
)
target_include_directories(stage222_20_interactive_notes_tests PRIVATE guest-sdk/include)
target_link_libraries(stage222_20_interactive_notes_tests PRIVATE winios_core)
winios_set_warnings(stage222_20_interactive_notes_tests)
add_test(NAME stage222_20_interactive_notes_tests COMMAND stage222_20_interactive_notes_tests)

add_executable(stage222_21_runtime_monitor_tests
    tests/unit/stage222_21_runtime_monitor_tests.cpp
)
target_include_directories(stage222_21_runtime_monitor_tests PRIVATE guest-sdk/include)
target_link_libraries(stage222_21_runtime_monitor_tests PRIVATE winios_core)
winios_set_warnings(stage222_21_runtime_monitor_tests)
add_test(NAME stage222_21_runtime_monitor_tests COMMAND stage222_21_runtime_monitor_tests)

add_executable(stage222_22_multi_app_desktop_tests
    tests/unit/stage222_22_multi_app_desktop_tests.cpp
)
target_include_directories(stage222_22_multi_app_desktop_tests PRIVATE guest-sdk/include)
target_link_libraries(stage222_22_multi_app_desktop_tests PRIVATE winios_core)
winios_set_warnings(stage222_22_multi_app_desktop_tests)
add_test(NAME stage222_22_multi_app_desktop_tests COMMAND stage222_22_multi_app_desktop_tests)

add_executable(stage222_23_adversarial_tests
    tests/unit/stage222_23_adversarial_tests.cpp
)
target_include_directories(stage222_23_adversarial_tests PRIVATE guest-sdk/include)
target_link_libraries(stage222_23_adversarial_tests PRIVATE winios_core)
winios_set_warnings(stage222_23_adversarial_tests)
add_test(NAME stage222_23_adversarial_tests COMMAND stage222_23_adversarial_tests)

add_executable(stage223_2_app_framework_tests
    tests/unit/stage223_2_app_framework_tests.cpp
    guest-sdk/lib/winios_runtime.c
)
target_compile_definitions(stage223_2_app_framework_tests PRIVATE WINIOS_WINDOW_TEST_OVERRIDE=1)
target_include_directories(stage223_2_app_framework_tests PRIVATE guest-sdk/include)
target_link_libraries(stage223_2_app_framework_tests PRIVATE winios_core)
winios_set_warnings(stage223_2_app_framework_tests)
add_test(NAME stage223_2_app_framework_tests COMMAND stage223_2_app_framework_tests)

add_executable(stage223_4_layout_engine_tests
    tests/unit/stage223_4_layout_engine_tests.cpp
    guest-sdk/lib/winios_runtime.c
)
target_include_directories(stage223_4_layout_engine_tests PRIVATE guest-sdk/include)
target_link_libraries(stage223_4_layout_engine_tests PRIVATE winios_core)
winios_set_warnings(stage223_4_layout_engine_tests)
add_test(NAME stage223_4_layout_engine_tests COMMAND stage223_4_layout_engine_tests)

add_executable(stage223_7_ui_component_tests
    tests/unit/stage223_7_ui_component_tests.cpp
    guest-sdk/lib/winios_runtime.c
)
target_include_directories(stage223_7_ui_component_tests PRIVATE guest-sdk/include)
target_link_libraries(stage223_7_ui_component_tests PRIVATE winios_core)
winios_set_warnings(stage223_7_ui_component_tests)
add_test(NAME stage223_7_ui_component_tests COMMAND stage223_7_ui_component_tests)

add_executable(stage223_10_window_interaction_tests
    tests/unit/stage223_10_window_interaction_tests.cpp
)
target_include_directories(stage223_10_window_interaction_tests PRIVATE guest-sdk/include)
target_link_libraries(stage223_10_window_interaction_tests PRIVATE winios_core)
winios_set_warnings(stage223_10_window_interaction_tests)
add_test(NAME stage223_10_window_interaction_tests COMMAND stage223_10_window_interaction_tests)

add_executable(stage223_11_input_provenance_tests
    tests/unit/stage223_11_input_provenance_tests.cpp
)
target_include_directories(stage223_11_input_provenance_tests PRIVATE guest-sdk/include)
target_link_libraries(stage223_11_input_provenance_tests PRIVATE winios_core)
winios_set_warnings(stage223_11_input_provenance_tests)
add_test(NAME stage223_11_input_provenance_tests COMMAND stage223_11_input_provenance_tests)

add_executable(stage223_14_clipboard_interop_tests
    tests/unit/stage223_14_clipboard_interop_tests.cpp
)
target_include_directories(stage223_14_clipboard_interop_tests PRIVATE guest-sdk/include)
target_link_libraries(stage223_14_clipboard_interop_tests PRIVATE winios_core)
winios_set_warnings(stage223_14_clipboard_interop_tests)
add_test(NAME stage223_14_clipboard_interop_tests COMMAND stage223_14_clipboard_interop_tests)

add_executable(stage223_16_compositor_damage_tests
    tests/unit/stage223_16_compositor_damage_tests.cpp
)
target_include_directories(stage223_16_compositor_damage_tests PRIVATE guest-sdk/include)
target_link_libraries(stage223_16_compositor_damage_tests PRIVATE winios_core)
winios_set_warnings(stage223_16_compositor_damage_tests)
add_test(NAME stage223_16_compositor_damage_tests COMMAND stage223_16_compositor_damage_tests)

add_executable(stage223_19_calculator_tests
    tests/unit/stage223_19_calculator_tests.cpp
)
target_include_directories(stage223_19_calculator_tests PRIVATE guest-sdk/include)
target_link_libraries(stage223_19_calculator_tests PRIVATE winios_core)
winios_set_warnings(stage223_19_calculator_tests)
add_test(NAME stage223_19_calculator_tests COMMAND stage223_19_calculator_tests)

add_executable(stage223_20_notes_v2_tests
    tests/unit/stage223_20_notes_v2_tests.cpp
)
target_include_directories(stage223_20_notes_v2_tests PRIVATE guest-sdk/include)
target_link_libraries(stage223_20_notes_v2_tests PRIVATE winios_core)
winios_set_warnings(stage223_20_notes_v2_tests)
add_test(NAME stage223_20_notes_v2_tests COMMAND stage223_20_notes_v2_tests)

add_executable(stage223_21_resource_browser_tests
    tests/unit/stage223_21_resource_browser_tests.cpp
)
target_include_directories(stage223_21_resource_browser_tests PRIVATE guest-sdk/include)
target_link_libraries(stage223_21_resource_browser_tests PRIVATE winios_core)
winios_set_warnings(stage223_21_resource_browser_tests)
add_test(NAME stage223_21_resource_browser_tests COMMAND stage223_21_resource_browser_tests)

add_executable(stage223_22_three_app_desktop_tests
    tests/unit/stage223_22_three_app_desktop_tests.cpp
)
target_include_directories(stage223_22_three_app_desktop_tests PRIVATE guest-sdk/include)
target_link_libraries(stage223_22_three_app_desktop_tests PRIVATE winios_core)
winios_set_warnings(stage223_22_three_app_desktop_tests)
add_test(NAME stage223_22_three_app_desktop_tests COMMAND stage223_22_three_app_desktop_tests)

add_executable(stage223_23_security_fuzzing_tests
    tests/unit/stage223_23_security_fuzzing_tests.cpp
    guest-sdk/lib/winios_runtime.c
)
target_include_directories(stage223_23_security_fuzzing_tests PRIVATE guest-sdk/include)
target_link_libraries(stage223_23_security_fuzzing_tests PRIVATE winios_core)
winios_set_warnings(stage223_23_security_fuzzing_tests)
add_test(NAME stage223_23_security_fuzzing_tests COMMAND stage223_23_security_fuzzing_tests)

# ============================================================================
# Campaign 224: Guest Application Platform Services, Package Management,
# Permissions, Sandboxed Storage, IPC v2, Supervisor, Configuration & Launch
# ============================================================================

add_executable(stage224_3_package_validation_tests
    tests/unit/stage224_3_package_validation_tests.cpp
)
target_include_directories(stage224_3_package_validation_tests PRIVATE guest-sdk/include)
target_link_libraries(stage224_3_package_validation_tests PRIVATE winios_core)
winios_set_warnings(stage224_3_package_validation_tests)
add_test(NAME stage224_3_package_validation_tests COMMAND stage224_3_package_validation_tests)

add_executable(stage224_5_app_registry_tests
    tests/unit/stage224_5_app_registry_tests.cpp
)
target_include_directories(stage224_5_app_registry_tests PRIVATE guest-sdk/include)
target_link_libraries(stage224_5_app_registry_tests PRIVATE winios_core)
winios_set_warnings(stage224_5_app_registry_tests)
add_test(NAME stage224_5_app_registry_tests COMMAND stage224_5_app_registry_tests)

add_executable(stage224_6_package_installer_tests
    tests/unit/stage224_6_package_installer_tests.cpp
)
target_include_directories(stage224_6_package_installer_tests PRIVATE guest-sdk/include)
target_link_libraries(stage224_6_package_installer_tests PRIVATE winios_core)
winios_set_warnings(stage224_6_package_installer_tests)
add_test(NAME stage224_6_package_installer_tests COMMAND stage224_6_package_installer_tests)

add_executable(stage224_9_permissions_identity_tests
    tests/unit/stage224_9_permissions_identity_tests.cpp
)
target_include_directories(stage224_9_permissions_identity_tests PRIVATE guest-sdk/include)
target_link_libraries(stage224_9_permissions_identity_tests PRIVATE winios_core)
winios_set_warnings(stage224_9_permissions_identity_tests)
add_test(NAME stage224_9_permissions_identity_tests COMMAND stage224_9_permissions_identity_tests)

add_executable(stage224_11_storage_quota_recovery_tests
    tests/unit/stage224_11_storage_quota_recovery_tests.cpp
)
target_include_directories(stage224_11_storage_quota_recovery_tests PRIVATE guest-sdk/include)
target_link_libraries(stage224_11_storage_quota_recovery_tests PRIVATE winios_core)
winios_set_warnings(stage224_11_storage_quota_recovery_tests)
add_test(NAME stage224_11_storage_quota_recovery_tests COMMAND stage224_11_storage_quota_recovery_tests)

add_executable(stage224_13_ipc_reliability_tests
    tests/unit/stage224_13_ipc_reliability_tests.cpp
)
target_include_directories(stage224_13_ipc_reliability_tests PRIVATE guest-sdk/include)
target_link_libraries(stage224_13_ipc_reliability_tests PRIVATE winios_core)
winios_set_warnings(stage224_13_ipc_reliability_tests)
add_test(NAME stage224_13_ipc_reliability_tests COMMAND stage224_13_ipc_reliability_tests)

add_executable(stage224_15_supervisor_crash_tests
    tests/unit/stage224_15_supervisor_crash_tests.cpp
)
target_include_directories(stage224_15_supervisor_crash_tests PRIVATE guest-sdk/include)
target_link_libraries(stage224_15_supervisor_crash_tests PRIVATE winios_core)
winios_set_warnings(stage224_15_supervisor_crash_tests)
add_test(NAME stage224_15_supervisor_crash_tests COMMAND stage224_15_supervisor_crash_tests)

add_executable(stage224_17_configuration_tests
    tests/unit/stage224_17_configuration_tests.cpp
)
target_include_directories(stage224_17_configuration_tests PRIVATE guest-sdk/include)
target_link_libraries(stage224_17_configuration_tests PRIVATE winios_core)
winios_set_warnings(stage224_17_configuration_tests)
add_test(NAME stage224_17_configuration_tests COMMAND stage224_17_configuration_tests)

add_executable(stage224_18_diagnostics_logging_tests
    tests/unit/stage224_18_diagnostics_logging_tests.cpp
)
target_include_directories(stage224_18_diagnostics_logging_tests PRIVATE guest-sdk/include)
target_link_libraries(stage224_18_diagnostics_logging_tests PRIVATE winios_core)
winios_set_warnings(stage224_18_diagnostics_logging_tests)
add_test(NAME stage224_18_diagnostics_logging_tests COMMAND stage224_18_diagnostics_logging_tests)

add_executable(stage224_19_desktop_launcher_tests
    tests/unit/stage224_19_desktop_launcher_tests.cpp
)
target_include_directories(stage224_19_desktop_launcher_tests PRIVATE guest-sdk/include)
target_link_libraries(stage224_19_desktop_launcher_tests PRIVATE winios_core)
winios_set_warnings(stage224_19_desktop_launcher_tests)
add_test(NAME stage224_19_desktop_launcher_tests COMMAND stage224_19_desktop_launcher_tests)

add_executable(stage224_22_platform_settings_tests
    tests/unit/stage224_22_platform_settings_tests.cpp
)
target_include_directories(stage224_22_platform_settings_tests PRIVATE guest-sdk/include)
target_link_libraries(stage224_22_platform_settings_tests PRIVATE winios_core)
winios_set_warnings(stage224_22_platform_settings_tests)
add_test(NAME stage224_22_platform_settings_tests COMMAND stage224_22_platform_settings_tests)

add_executable(stage224_22_ipc_messenger_tests
    tests/unit/stage224_22_ipc_messenger_tests.cpp
)
target_include_directories(stage224_22_ipc_messenger_tests PRIVATE guest-sdk/include)
target_link_libraries(stage224_22_ipc_messenger_tests PRIVATE winios_core)
winios_set_warnings(stage224_22_ipc_messenger_tests)
add_test(NAME stage224_22_ipc_messenger_tests COMMAND stage224_22_ipc_messenger_tests)

add_executable(stage224_23_security_fuzzing_tests
    tests/unit/stage224_23_security_fuzzing_tests.cpp
)
target_include_directories(stage224_23_security_fuzzing_tests PRIVATE guest-sdk/include)
target_link_libraries(stage224_23_security_fuzzing_tests PRIVATE winios_core)
winios_set_warnings(stage224_23_security_fuzzing_tests)
add_test(NAME stage224_23_security_fuzzing_tests COMMAND stage224_23_security_fuzzing_tests)

# ==============================================================================
# Campaign 225: Virtual Device Services & Hardware Abstraction
# ==============================================================================

add_executable(stage225_3_device_registry_tests
    tests/unit/stage225_3_device_registry_tests.cpp
)
target_include_directories(stage225_3_device_registry_tests PRIVATE guest-sdk/include)
target_link_libraries(stage225_3_device_registry_tests PRIVATE winios_core)
winios_set_warnings(stage225_3_device_registry_tests)
add_test(NAME stage225_3_device_registry_tests COMMAND stage225_3_device_registry_tests)

add_executable(stage225_5_device_capability_tests
    tests/unit/stage225_5_device_capability_tests.cpp
)
target_include_directories(stage225_5_device_capability_tests PRIVATE guest-sdk/include)
target_link_libraries(stage225_5_device_capability_tests PRIVATE winios_core)
winios_set_warnings(stage225_5_device_capability_tests)
add_test(NAME stage225_5_device_capability_tests COMMAND stage225_5_device_capability_tests)

add_executable(stage225_6_display_service_tests
    tests/unit/stage225_6_display_service_tests.cpp
)
target_include_directories(stage225_6_display_service_tests PRIVATE guest-sdk/include)
target_link_libraries(stage225_6_display_service_tests PRIVATE winios_core)
winios_set_warnings(stage225_6_display_service_tests)
add_test(NAME stage225_6_display_service_tests COMMAND stage225_6_display_service_tests)

add_executable(stage225_8_input_device_tests
    tests/unit/stage225_8_input_device_tests.cpp
)
target_include_directories(stage225_8_input_device_tests PRIVATE guest-sdk/include)
target_link_libraries(stage225_8_input_device_tests PRIVATE winios_core)
winios_set_warnings(stage225_8_input_device_tests)
add_test(NAME stage225_8_input_device_tests COMMAND stage225_8_input_device_tests)

add_executable(stage225_10_audio_service_tests
    tests/unit/stage225_10_audio_service_tests.cpp
)
target_include_directories(stage225_10_audio_service_tests PRIVATE guest-sdk/include)
target_link_libraries(stage225_10_audio_service_tests PRIVATE winios_core)
winios_set_warnings(stage225_10_audio_service_tests)
add_test(NAME stage225_10_audio_service_tests COMMAND stage225_10_audio_service_tests)

add_executable(stage225_12_sensor_service_tests
    tests/unit/stage225_12_sensor_service_tests.cpp
)
target_include_directories(stage225_12_sensor_service_tests PRIVATE guest-sdk/include)
target_link_libraries(stage225_12_sensor_service_tests PRIVATE winios_core)
winios_set_warnings(stage225_12_sensor_service_tests)
add_test(NAME stage225_12_sensor_service_tests COMMAND stage225_12_sensor_service_tests)

add_executable(stage225_14_network_service_tests
    tests/unit/stage225_14_network_service_tests.cpp
)
target_include_directories(stage225_14_network_service_tests PRIVATE guest-sdk/include)
target_link_libraries(stage225_14_network_service_tests PRIVATE winios_core)
winios_set_warnings(stage225_14_network_service_tests)
add_test(NAME stage225_14_network_service_tests COMMAND stage225_14_network_service_tests)

add_executable(stage225_16_clock_timer_tests
    tests/unit/stage225_16_clock_timer_tests.cpp
)
target_include_directories(stage225_16_clock_timer_tests PRIVATE guest-sdk/include)
target_link_libraries(stage225_16_clock_timer_tests PRIVATE winios_core)
winios_set_warnings(stage225_16_clock_timer_tests)
add_test(NAME stage225_16_clock_timer_tests COMMAND stage225_16_clock_timer_tests)

add_executable(stage225_18_notification_tests
    tests/unit/stage225_18_notification_tests.cpp
)
target_include_directories(stage225_18_notification_tests PRIVATE guest-sdk/include)
target_link_libraries(stage225_18_notification_tests PRIVATE winios_core)
winios_set_warnings(stage225_18_notification_tests)
add_test(NAME stage225_18_notification_tests COMMAND stage225_18_notification_tests)

add_executable(stage225_21_device_center_tests
    tests/unit/stage225_21_device_center_tests.cpp
)
target_include_directories(stage225_21_device_center_tests PRIVATE guest-sdk/include)
target_link_libraries(stage225_21_device_center_tests PRIVATE winios_core)
winios_set_warnings(stage225_21_device_center_tests)
add_test(NAME stage225_21_device_center_tests COMMAND stage225_21_device_center_tests)

add_executable(stage225_21_system_monitor_tests
    tests/unit/stage225_21_system_monitor_tests.cpp
)
target_include_directories(stage225_21_system_monitor_tests PRIVATE guest-sdk/include)
target_link_libraries(stage225_21_system_monitor_tests PRIVATE winios_core)
winios_set_warnings(stage225_21_system_monitor_tests)
add_test(NAME stage225_21_system_monitor_tests COMMAND stage225_21_system_monitor_tests)

add_executable(stage225_22_multi_app_device_tests
    tests/unit/stage225_22_multi_app_device_tests.cpp
)
target_include_directories(stage225_22_multi_app_device_tests PRIVATE guest-sdk/include)
target_link_libraries(stage225_22_multi_app_device_tests PRIVATE winios_core)
winios_set_warnings(stage225_22_multi_app_device_tests)
add_test(NAME stage225_22_multi_app_device_tests COMMAND stage225_22_multi_app_device_tests)

add_executable(stage225_23_adversarial_tests
    tests/unit/stage225_23_adversarial_tests.cpp
)
target_include_directories(stage225_23_adversarial_tests PRIVATE guest-sdk/include)
target_link_libraries(stage225_23_adversarial_tests PRIVATE winios_core)
winios_set_warnings(stage225_23_adversarial_tests)
add_test(NAME stage225_23_adversarial_tests COMMAND stage225_23_adversarial_tests)

# Campaign 226 Tests
add_executable(stage226_3_window_manager_tests
    tests/unit/stage226_3_window_manager_tests.cpp
)
target_include_directories(stage226_3_window_manager_tests PRIVATE guest-sdk/include)
target_link_libraries(stage226_3_window_manager_tests PRIVATE winios_core)
winios_set_warnings(stage226_3_window_manager_tests)
add_test(NAME stage226_3_window_manager_tests COMMAND stage226_3_window_manager_tests)

add_executable(stage226_4_compositor_tests
    tests/unit/stage226_4_compositor_tests.cpp
)
target_include_directories(stage226_4_compositor_tests PRIVATE guest-sdk/include)
target_link_libraries(stage226_4_compositor_tests PRIVATE winios_core)
winios_set_warnings(stage226_4_compositor_tests)
add_test(NAME stage226_4_compositor_tests COMMAND stage226_4_compositor_tests)

add_executable(stage226_6_pointer_routing_tests
    tests/unit/stage226_6_pointer_routing_tests.cpp
)
target_include_directories(stage226_6_pointer_routing_tests PRIVATE guest-sdk/include)
target_link_libraries(stage226_6_pointer_routing_tests PRIVATE winios_core)
winios_set_warnings(stage226_6_pointer_routing_tests)
add_test(NAME stage226_6_pointer_routing_tests COMMAND stage226_6_pointer_routing_tests)

add_executable(stage226_7_keyboard_focus_tests
    tests/unit/stage226_7_keyboard_focus_tests.cpp
)
target_include_directories(stage226_7_keyboard_focus_tests PRIVATE guest-sdk/include)
target_link_libraries(stage226_7_keyboard_focus_tests PRIVATE winios_core)
winios_set_warnings(stage226_7_keyboard_focus_tests)
add_test(NAME stage226_7_keyboard_focus_tests COMMAND stage226_7_keyboard_focus_tests)

add_executable(stage226_10_notification_overlay_tests
    tests/unit/stage226_10_notification_overlay_tests.cpp
)
target_include_directories(stage226_10_notification_overlay_tests PRIVATE guest-sdk/include)
target_link_libraries(stage226_10_notification_overlay_tests PRIVATE winios_core)
winios_set_warnings(stage226_10_notification_overlay_tests)
add_test(NAME stage226_10_notification_overlay_tests COMMAND stage226_10_notification_overlay_tests)

add_executable(stage226_11_desktop_event_loop_tests
    tests/unit/stage226_11_desktop_event_loop_tests.cpp
)
target_include_directories(stage226_11_desktop_event_loop_tests PRIVATE guest-sdk/include)
target_link_libraries(stage226_11_desktop_event_loop_tests PRIVATE winios_core)
winios_set_warnings(stage226_11_desktop_event_loop_tests)
add_test(NAME stage226_11_desktop_event_loop_tests COMMAND stage226_11_desktop_event_loop_tests)

add_executable(stage226_12_abi_v2_syscall_tests
    tests/unit/stage226_12_abi_v2_syscall_tests.cpp
)
target_include_directories(stage226_12_abi_v2_syscall_tests PRIVATE guest-sdk/include)
target_link_libraries(stage226_12_abi_v2_syscall_tests PRIVATE winios_core)
winios_set_warnings(stage226_12_abi_v2_syscall_tests)
add_test(NAME stage226_12_abi_v2_syscall_tests COMMAND stage226_12_abi_v2_syscall_tests)

add_executable(stage226_19_multiwindow_app_tests
    tests/unit/stage226_19_multiwindow_app_tests.cpp
)
target_include_directories(stage226_19_multiwindow_app_tests PRIVATE guest-sdk/include)
target_link_libraries(stage226_19_multiwindow_app_tests PRIVATE winios_core)
winios_set_warnings(stage226_19_multiwindow_app_tests)
add_test(NAME stage226_19_multiwindow_app_tests COMMAND stage226_19_multiwindow_app_tests)

add_executable(stage226_20_multi_app_tests
    tests/unit/stage226_20_multi_app_tests.cpp
)
target_include_directories(stage226_20_multi_app_tests PRIVATE guest-sdk/include)
target_link_libraries(stage226_20_multi_app_tests PRIVATE winios_core)
winios_set_warnings(stage226_20_multi_app_tests)
add_test(NAME stage226_20_multi_app_tests COMMAND stage226_20_multi_app_tests)

add_executable(stage226_21_deterministic_replay_tests
    tests/unit/stage226_21_deterministic_replay_tests.cpp
)
target_include_directories(stage226_21_deterministic_replay_tests PRIVATE guest-sdk/include)
target_link_libraries(stage226_21_deterministic_replay_tests PRIVATE winios_core)
winios_set_warnings(stage226_21_deterministic_replay_tests)
add_test(NAME stage226_21_deterministic_replay_tests COMMAND stage226_21_deterministic_replay_tests)

add_executable(stage226_22_adversarial_tests
    tests/unit/stage226_22_adversarial_tests.cpp
)
target_include_directories(stage226_22_adversarial_tests PRIVATE guest-sdk/include)
target_link_libraries(stage226_22_adversarial_tests PRIVATE winios_core)
winios_set_warnings(stage226_22_adversarial_tests)
add_test(NAME stage226_22_adversarial_tests COMMAND stage226_22_adversarial_tests)

# ==============================================================================
# Campaign 227 - Document Services, File Picker, App Associations & Sessions
# ==============================================================================

add_executable(stage227_3_document_registry_tests
    tests/unit/stage227_3_document_registry_tests.cpp
)
target_include_directories(stage227_3_document_registry_tests PRIVATE guest-sdk/include)
target_link_libraries(stage227_3_document_registry_tests PRIVATE winios_core)
winios_set_warnings(stage227_3_document_registry_tests)
add_test(NAME stage227_3_document_registry_tests COMMAND stage227_3_document_registry_tests)

add_executable(stage227_4_app_association_tests
    tests/unit/stage227_4_app_association_tests.cpp
)
target_include_directories(stage227_4_app_association_tests PRIVATE guest-sdk/include)
target_link_libraries(stage227_4_app_association_tests PRIVATE winios_core)
winios_set_warnings(stage227_4_app_association_tests)
add_test(NAME stage227_4_app_association_tests COMMAND stage227_4_app_association_tests)

add_executable(stage227_6_file_picker_tests
    tests/unit/stage227_6_file_picker_tests.cpp
)
target_include_directories(stage227_6_file_picker_tests PRIVATE guest-sdk/include)
target_link_libraries(stage227_6_file_picker_tests PRIVATE winios_core)
winios_set_warnings(stage227_6_file_picker_tests)
add_test(NAME stage227_6_file_picker_tests COMMAND stage227_6_file_picker_tests)

add_executable(stage227_8_document_stream_tests
    tests/unit/stage227_8_document_stream_tests.cpp
)
target_include_directories(stage227_8_document_stream_tests PRIVATE guest-sdk/include)
target_link_libraries(stage227_8_document_stream_tests PRIVATE winios_core)
winios_set_warnings(stage227_8_document_stream_tests)
add_test(NAME stage227_8_document_stream_tests COMMAND stage227_8_document_stream_tests)

add_executable(stage227_11_recent_document_tests
    tests/unit/stage227_11_recent_document_tests.cpp
)
target_include_directories(stage227_11_recent_document_tests PRIVATE guest-sdk/include)
target_link_libraries(stage227_11_recent_document_tests PRIVATE winios_core)
winios_set_warnings(stage227_11_recent_document_tests)
add_test(NAME stage227_11_recent_document_tests COMMAND stage227_11_recent_document_tests)

add_executable(stage227_12_document_syscall_tests
    tests/unit/stage227_12_document_syscall_tests.cpp
)
target_include_directories(stage227_12_document_syscall_tests PRIVATE guest-sdk/include)
target_link_libraries(stage227_12_document_syscall_tests PRIVATE winios_core)
winios_set_warnings(stage227_12_document_syscall_tests)
add_test(NAME stage227_12_document_syscall_tests COMMAND stage227_12_document_syscall_tests)

add_executable(stage227_18_session_persistence_tests
    tests/unit/stage227_18_session_persistence_tests.cpp
)
target_include_directories(stage227_18_session_persistence_tests PRIVATE guest-sdk/include)
target_link_libraries(stage227_18_session_persistence_tests PRIVATE winios_core)
winios_set_warnings(stage227_18_session_persistence_tests)
add_test(NAME stage227_18_session_persistence_tests COMMAND stage227_18_session_persistence_tests)

add_executable(stage227_21_text_editor_workload_tests
    tests/unit/stage227_21_text_editor_workload_tests.cpp
)
target_include_directories(stage227_21_text_editor_workload_tests PRIVATE guest-sdk/include)
target_link_libraries(stage227_21_text_editor_workload_tests PRIVATE winios_core)
winios_set_warnings(stage227_21_text_editor_workload_tests)
add_test(NAME stage227_21_text_editor_workload_tests COMMAND stage227_21_text_editor_workload_tests)

add_executable(stage227_22_multi_app_document_tests
    tests/unit/stage227_22_multi_app_document_tests.cpp
)
target_include_directories(stage227_22_multi_app_document_tests PRIVATE guest-sdk/include)
target_link_libraries(stage227_22_multi_app_document_tests PRIVATE winios_core)
winios_set_warnings(stage227_22_multi_app_document_tests)
add_test(NAME stage227_22_multi_app_document_tests COMMAND stage227_22_multi_app_document_tests)

add_executable(stage227_23_adversarial_tests
    tests/unit/stage227_23_adversarial_tests.cpp
)
target_include_directories(stage227_23_adversarial_tests PRIVATE guest-sdk/include)
target_link_libraries(stage227_23_adversarial_tests PRIVATE winios_core)
winios_set_warnings(stage227_23_adversarial_tests)
add_test(NAME stage227_23_adversarial_tests COMMAND stage227_23_adversarial_tests)

# ==============================================================================
# CAMPAIGN 228 TESTS (Stages 228.0 - 228.24)
# ==============================================================================
add_executable(stage228_3_settings_schema_tests
    tests/unit/stage228_3_settings_schema_tests.cpp
)
target_include_directories(stage228_3_settings_schema_tests PRIVATE guest-sdk/include)
target_link_libraries(stage228_3_settings_schema_tests PRIVATE winios_core)
winios_set_warnings(stage228_3_settings_schema_tests)
add_test(NAME stage228_3_settings_schema_tests COMMAND stage228_3_settings_schema_tests)

add_executable(stage228_4_system_state_manager_tests
    tests/unit/stage228_4_system_state_manager_tests.cpp
)
target_include_directories(stage228_4_system_state_manager_tests PRIVATE guest-sdk/include)
target_link_libraries(stage228_4_system_state_manager_tests PRIVATE winios_core)
winios_set_warnings(stage228_4_system_state_manager_tests)
add_test(NAME stage228_4_system_state_manager_tests COMMAND stage228_4_system_state_manager_tests)

add_executable(stage228_5_appearance_service_tests
    tests/unit/stage228_5_appearance_service_tests.cpp
)
target_include_directories(stage228_5_appearance_service_tests PRIVATE guest-sdk/include)
target_link_libraries(stage228_5_appearance_service_tests PRIVATE winios_core)
winios_set_warnings(stage228_5_appearance_service_tests)
add_test(NAME stage228_5_appearance_service_tests COMMAND stage228_5_appearance_service_tests)

add_executable(stage228_11_control_center_tests
    tests/unit/stage228_11_control_center_tests.cpp
)
target_include_directories(stage228_11_control_center_tests PRIVATE guest-sdk/include)
target_link_libraries(stage228_11_control_center_tests PRIVATE winios_core)
winios_set_warnings(stage228_11_control_center_tests)
add_test(NAME stage228_11_control_center_tests COMMAND stage228_11_control_center_tests)

add_executable(stage228_14_task_manager_tests
    tests/unit/stage228_14_task_manager_tests.cpp
)
target_include_directories(stage228_14_task_manager_tests PRIVATE guest-sdk/include)
target_link_libraries(stage228_14_task_manager_tests PRIVATE winios_core)
winios_set_warnings(stage228_14_task_manager_tests)
add_test(NAME stage228_14_task_manager_tests COMMAND stage228_14_task_manager_tests)

add_executable(stage228_17_accessibility_service_tests
    tests/unit/stage228_17_accessibility_service_tests.cpp
)
target_include_directories(stage228_17_accessibility_service_tests PRIVATE guest-sdk/include)
target_link_libraries(stage228_17_accessibility_service_tests PRIVATE winios_core)
winios_set_warnings(stage228_17_accessibility_service_tests)
add_test(NAME stage228_17_accessibility_service_tests COMMAND stage228_17_accessibility_service_tests)

add_executable(stage228_12_settings_syscall_tests
    tests/unit/stage228_12_settings_syscall_tests.cpp
)
target_include_directories(stage228_12_settings_syscall_tests PRIVATE guest-sdk/include)
target_link_libraries(stage228_12_settings_syscall_tests PRIVATE winios_core)
winios_set_warnings(stage228_12_settings_syscall_tests)
add_test(NAME stage228_12_settings_syscall_tests COMMAND stage228_12_settings_syscall_tests)

add_executable(stage228_21_settings_workload_tests
    tests/unit/stage228_21_settings_workload_tests.cpp
)
target_include_directories(stage228_21_settings_workload_tests PRIVATE guest-sdk/include)
target_link_libraries(stage228_21_settings_workload_tests PRIVATE winios_core)
winios_set_warnings(stage228_21_settings_workload_tests)
add_test(NAME stage228_21_settings_workload_tests COMMAND stage228_21_settings_workload_tests)

add_executable(stage228_22_multitasking_scenario_tests
    tests/unit/stage228_22_multitasking_scenario_tests.cpp
)
target_include_directories(stage228_22_multitasking_scenario_tests PRIVATE guest-sdk/include)
target_link_libraries(stage228_22_multitasking_scenario_tests PRIVATE winios_core)
winios_set_warnings(stage228_22_multitasking_scenario_tests)
add_test(NAME stage228_22_multitasking_scenario_tests COMMAND stage228_22_multitasking_scenario_tests)

add_executable(stage228_23_adversarial_tests
    tests/unit/stage228_23_adversarial_tests.cpp
)
target_include_directories(stage228_23_adversarial_tests PRIVATE guest-sdk/include)
target_link_libraries(stage228_23_adversarial_tests PRIVATE winios_core)
winios_set_warnings(stage228_23_adversarial_tests)
add_test(NAME stage228_23_adversarial_tests COMMAND stage228_23_adversarial_tests)

# ==============================================================================
# Campaign 229: Platform Reliability, Security, Diagnostics & SDK Conformance
# ==============================================================================

add_executable(stage229_2_platform_error_lifecycle_tests
    tests/unit/stage229_2_platform_error_lifecycle_tests.cpp
)
target_include_directories(stage229_2_platform_error_lifecycle_tests PRIVATE guest-sdk/include)
target_link_libraries(stage229_2_platform_error_lifecycle_tests PRIVATE winios_core)
winios_set_warnings(stage229_2_platform_error_lifecycle_tests)
add_test(NAME stage229_2_platform_error_lifecycle_tests COMMAND stage229_2_platform_error_lifecycle_tests)

add_executable(stage229_4_system_state_manager_hardened_tests
    tests/unit/stage229_4_system_state_manager_hardened_tests.cpp
)
target_include_directories(stage229_4_system_state_manager_hardened_tests PRIVATE guest-sdk/include)
target_link_libraries(stage229_4_system_state_manager_hardened_tests PRIVATE winios_core)
winios_set_warnings(stage229_4_system_state_manager_hardened_tests)
add_test(NAME stage229_4_system_state_manager_hardened_tests COMMAND stage229_4_system_state_manager_hardened_tests)

add_executable(stage229_7_syscall_conformance_tests
    tests/unit/stage229_7_syscall_conformance_tests.cpp
)
target_include_directories(stage229_7_syscall_conformance_tests PRIVATE guest-sdk/include)
target_link_libraries(stage229_7_syscall_conformance_tests PRIVATE winios_core)
winios_set_warnings(stage229_7_syscall_conformance_tests)
add_test(NAME stage229_7_syscall_conformance_tests COMMAND stage229_7_syscall_conformance_tests)

add_executable(stage229_8_task_manager_lifecycle_tests
    tests/unit/stage229_8_task_manager_lifecycle_tests.cpp
)
target_include_directories(stage229_8_task_manager_lifecycle_tests PRIVATE guest-sdk/include)
target_link_libraries(stage229_8_task_manager_lifecycle_tests PRIVATE winios_core)
winios_set_warnings(stage229_8_task_manager_lifecycle_tests)
add_test(NAME stage229_8_task_manager_lifecycle_tests COMMAND stage229_8_task_manager_lifecycle_tests)

add_executable(stage229_9_capability_isolation_tests
    tests/unit/stage229_9_capability_isolation_tests.cpp
)
target_include_directories(stage229_9_capability_isolation_tests PRIVATE guest-sdk/include)
target_link_libraries(stage229_9_capability_isolation_tests PRIVATE winios_core)
winios_set_warnings(stage229_9_capability_isolation_tests)
add_test(NAME stage229_9_capability_isolation_tests COMMAND stage229_9_capability_isolation_tests)

add_executable(stage229_11_diagnostics_query_tests
    tests/unit/stage229_11_diagnostics_query_tests.cpp
)
target_include_directories(stage229_11_diagnostics_query_tests PRIVATE guest-sdk/include)
target_link_libraries(stage229_11_diagnostics_query_tests PRIVATE winios_core)
winios_set_warnings(stage229_11_diagnostics_query_tests)
add_test(NAME stage229_11_diagnostics_query_tests COMMAND stage229_11_diagnostics_query_tests)

add_executable(stage229_14_crash_recovery_tests
    tests/unit/stage229_14_crash_recovery_tests.cpp
)
target_include_directories(stage229_14_crash_recovery_tests PRIVATE guest-sdk/include)
target_link_libraries(stage229_14_crash_recovery_tests PRIVATE winios_core)
winios_set_warnings(stage229_14_crash_recovery_tests)
add_test(NAME stage229_14_crash_recovery_tests COMMAND stage229_14_crash_recovery_tests)

add_executable(stage229_18_app_inspector_tests
    tests/unit/stage229_18_app_inspector_tests.cpp
)
target_include_directories(stage229_18_app_inspector_tests PRIVATE guest-sdk/include)
target_link_libraries(stage229_18_app_inspector_tests PRIVATE winios_core)
winios_set_warnings(stage229_18_app_inspector_tests)
add_test(NAME stage229_18_app_inspector_tests COMMAND stage229_18_app_inspector_tests)

add_executable(stage229_19_replay_divergence_tests
    tests/unit/stage229_19_replay_divergence_tests.cpp
)
target_include_directories(stage229_19_replay_divergence_tests PRIVATE guest-sdk/include)
target_link_libraries(stage229_19_replay_divergence_tests PRIVATE winios_core)
winios_set_warnings(stage229_19_replay_divergence_tests)
add_test(NAME stage229_19_replay_divergence_tests COMMAND stage229_19_replay_divergence_tests)

add_executable(stage229_21_workload_tests
    tests/unit/stage229_21_workload_tests.cpp
)
target_include_directories(stage229_21_workload_tests PRIVATE guest-sdk/include)
target_link_libraries(stage229_21_workload_tests PRIVATE winios_core)
winios_set_warnings(stage229_21_workload_tests)
add_test(NAME stage229_21_workload_tests COMMAND stage229_21_workload_tests)

add_executable(stage229_22_adversarial_tests
    tests/unit/stage229_22_adversarial_tests.cpp
)
target_include_directories(stage229_22_adversarial_tests PRIVATE guest-sdk/include)
target_link_libraries(stage229_22_adversarial_tests PRIVATE winios_core)
winios_set_warnings(stage229_22_adversarial_tests)
add_test(NAME stage229_22_adversarial_tests COMMAND stage229_22_adversarial_tests)

add_executable(stage230_1_process_identity_tests
    tests/unit/stage230_1_process_identity_tests.cpp
)
target_include_directories(stage230_1_process_identity_tests PRIVATE guest-sdk/include)
target_link_libraries(stage230_1_process_identity_tests PRIVATE winios_core)
winios_set_warnings(stage230_1_process_identity_tests)
add_test(NAME stage230_1_process_identity_tests COMMAND stage230_1_process_identity_tests)

add_executable(stage230_4_package_v3_tests
    tests/unit/stage230_4_package_v3_tests.cpp
)
target_include_directories(stage230_4_package_v3_tests PRIVATE guest-sdk/include)
target_link_libraries(stage230_4_package_v3_tests PRIVATE winios_core)
winios_set_warnings(stage230_4_package_v3_tests)
add_test(NAME stage230_4_package_v3_tests COMMAND stage230_4_package_v3_tests)

add_executable(stage230_9_launch_pipeline_tests
    tests/unit/stage230_9_launch_pipeline_tests.cpp
)
target_include_directories(stage230_9_launch_pipeline_tests PRIVATE guest-sdk/include)
target_link_libraries(stage230_9_launch_pipeline_tests PRIVATE winios_core)
winios_set_warnings(stage230_9_launch_pipeline_tests)
add_test(NAME stage230_9_launch_pipeline_tests COMMAND stage230_9_launch_pipeline_tests)

add_executable(stage230_10_app_cli_generator_tests
    tests/unit/stage230_10_app_cli_generator_tests.cpp
)
target_include_directories(stage230_10_app_cli_generator_tests PRIVATE guest-sdk/include)
target_link_libraries(stage230_10_app_cli_generator_tests PRIVATE winios_core)
winios_set_warnings(stage230_10_app_cli_generator_tests)
add_test(NAME stage230_10_app_cli_generator_tests COMMAND stage230_10_app_cli_generator_tests)

add_executable(stage230_14_debugger_workflow_tests
    tests/unit/stage230_14_debugger_workflow_tests.cpp
)
target_include_directories(stage230_14_debugger_workflow_tests PRIVATE guest-sdk/include)
target_link_libraries(stage230_14_debugger_workflow_tests PRIVATE winios_core)
winios_set_warnings(stage230_14_debugger_workflow_tests)
add_test(NAME stage230_14_debugger_workflow_tests COMMAND stage230_14_debugger_workflow_tests)

add_executable(stage230_15_profiler_tests
    tests/unit/stage230_15_profiler_tests.cpp
)
target_include_directories(stage230_15_profiler_tests PRIVATE guest-sdk/include)
target_link_libraries(stage230_15_profiler_tests PRIVATE winios_core)
winios_set_warnings(stage230_15_profiler_tests)
add_test(NAME stage230_15_profiler_tests COMMAND stage230_15_profiler_tests)

add_executable(stage230_16_compat_framework_tests
    tests/unit/stage230_16_compat_framework_tests.cpp
)
target_include_directories(stage230_16_compat_framework_tests PRIVATE guest-sdk/include)
target_link_libraries(stage230_16_compat_framework_tests PRIVATE winios_core)
winios_set_warnings(stage230_16_compat_framework_tests)
add_test(NAME stage230_16_compat_framework_tests COMMAND stage230_16_compat_framework_tests)

add_executable(stage230_17_abi_compat_tests
    tests/unit/stage230_17_abi_compat_tests.cpp
)
target_include_directories(stage230_17_abi_compat_tests PRIVATE guest-sdk/include)
target_link_libraries(stage230_17_abi_compat_tests PRIVATE winios_core)
winios_set_warnings(stage230_17_abi_compat_tests)
add_test(NAME stage230_17_abi_compat_tests COMMAND stage230_17_abi_compat_tests)

add_executable(stage230_18_session_controller_tests
    tests/unit/stage230_18_session_controller_tests.cpp
)
target_include_directories(stage230_18_session_controller_tests PRIVATE guest-sdk/include)
target_link_libraries(stage230_18_session_controller_tests PRIVATE winios_core)
winios_set_warnings(stage230_18_session_controller_tests)
add_test(NAME stage230_18_session_controller_tests COMMAND stage230_18_session_controller_tests)

add_executable(stage230_19_ipc_workflow_tests
    tests/unit/stage230_19_ipc_workflow_tests.cpp
)
target_include_directories(stage230_19_ipc_workflow_tests PRIVATE guest-sdk/include)
target_link_libraries(stage230_19_ipc_workflow_tests PRIVATE winios_core)
winios_set_warnings(stage230_19_ipc_workflow_tests)
add_test(NAME stage230_19_ipc_workflow_tests COMMAND stage230_19_ipc_workflow_tests)

add_executable(stage230_20_doc_association_tests
    tests/unit/stage230_20_doc_association_tests.cpp
)
target_include_directories(stage230_20_doc_association_tests PRIVATE guest-sdk/include)
target_link_libraries(stage230_20_doc_association_tests PRIVATE winios_core)
winios_set_warnings(stage230_20_doc_association_tests)
add_test(NAME stage230_20_doc_association_tests COMMAND stage230_20_doc_association_tests)

add_executable(stage230_21_e2e_developer_workflow_tests
    tests/unit/stage230_21_e2e_developer_workflow_tests.cpp
)
target_include_directories(stage230_21_e2e_developer_workflow_tests PRIVATE guest-sdk/include)
target_link_libraries(stage230_21_e2e_developer_workflow_tests PRIVATE winios_core)
winios_set_warnings(stage230_21_e2e_developer_workflow_tests)
add_test(NAME stage230_21_e2e_developer_workflow_tests COMMAND stage230_21_e2e_developer_workflow_tests)

add_executable(stage230_22_adversarial_boundary_tests
    tests/unit/stage230_22_adversarial_boundary_tests.cpp
)
target_include_directories(stage230_22_adversarial_boundary_tests PRIVATE guest-sdk/include)
target_link_libraries(stage230_22_adversarial_boundary_tests PRIVATE winios_core)
winios_set_warnings(stage230_22_adversarial_boundary_tests)
add_test(NAME stage230_22_adversarial_boundary_tests COMMAND stage230_22_adversarial_boundary_tests)

# ==============================================================================
# Campaign 231: Package Authenticity, Transactional Runtime, ABI Conformance & Reproducible Developer Toolchain
# ==============================================================================

add_executable(stage231_2_security_primitives_tests
    tests/unit/stage231_2_security_primitives_tests.cpp
)
target_include_directories(stage231_2_security_primitives_tests PRIVATE guest-sdk/include)
target_link_libraries(stage231_2_security_primitives_tests PRIVATE winios_core)
winios_set_warnings(stage231_2_security_primitives_tests)
add_test(NAME stage231_2_security_primitives_tests COMMAND stage231_2_security_primitives_tests)

add_executable(stage231_4_trust_store_tests
    tests/unit/stage231_4_trust_store_tests.cpp
)
target_include_directories(stage231_4_trust_store_tests PRIVATE guest-sdk/include)
target_link_libraries(stage231_4_trust_store_tests PRIVATE winios_core)
winios_set_warnings(stage231_4_trust_store_tests)
add_test(NAME stage231_4_trust_store_tests COMMAND stage231_4_trust_store_tests)

add_executable(stage231_5_parser_hardening_tests
    tests/unit/stage231_5_parser_hardening_tests.cpp
)
target_include_directories(stage231_5_parser_hardening_tests PRIVATE guest-sdk/include)
target_link_libraries(stage231_5_parser_hardening_tests PRIVATE winios_core)
winios_set_warnings(stage231_5_parser_hardening_tests)
add_test(NAME stage231_5_parser_hardening_tests COMMAND stage231_5_parser_hardening_tests)

add_executable(stage231_6_canonical_path_tests
    tests/unit/stage231_6_canonical_path_tests.cpp
)
target_include_directories(stage231_6_canonical_path_tests PRIVATE guest-sdk/include)
target_link_libraries(stage231_6_canonical_path_tests PRIVATE winios_core)
winios_set_warnings(stage231_6_canonical_path_tests)
add_test(NAME stage231_6_canonical_path_tests COMMAND stage231_6_canonical_path_tests)

add_executable(stage231_7_crash_consistent_installer_tests
    tests/unit/stage231_7_crash_consistent_installer_tests.cpp
)
target_include_directories(stage231_7_crash_consistent_installer_tests PRIVATE guest-sdk/include)
target_link_libraries(stage231_7_crash_consistent_installer_tests PRIVATE winios_core)
winios_set_warnings(stage231_7_crash_consistent_installer_tests)
add_test(NAME stage231_7_crash_consistent_installer_tests COMMAND stage231_7_crash_consistent_installer_tests)

add_executable(stage231_8_recovery_reconciliation_tests
    tests/unit/stage231_8_recovery_reconciliation_tests.cpp
)
target_include_directories(stage231_8_recovery_reconciliation_tests PRIVATE guest-sdk/include)
target_link_libraries(stage231_8_recovery_reconciliation_tests PRIVATE winios_core)
winios_set_warnings(stage231_8_recovery_reconciliation_tests)
add_test(NAME stage231_8_recovery_reconciliation_tests COMMAND stage231_8_recovery_reconciliation_tests)

add_executable(stage231_9_process_identity_hardening_tests
    tests/unit/stage231_9_process_identity_hardening_tests.cpp
)
target_include_directories(stage231_9_process_identity_hardening_tests PRIVATE guest-sdk/include)
target_link_libraries(stage231_9_process_identity_hardening_tests PRIVATE winios_core)
winios_set_warnings(stage231_9_process_identity_hardening_tests)
add_test(NAME stage231_9_process_identity_hardening_tests COMMAND stage231_9_process_identity_hardening_tests)

add_executable(stage231_10_ipc_token_security_tests
    tests/unit/stage231_10_ipc_token_security_tests.cpp
)
target_include_directories(stage231_10_ipc_token_security_tests PRIVATE guest-sdk/include)
target_link_libraries(stage231_10_ipc_token_security_tests PRIVATE winios_core)
winios_set_warnings(stage231_10_ipc_token_security_tests)
add_test(NAME stage231_10_ipc_token_security_tests COMMAND stage231_10_ipc_token_security_tests)

add_executable(stage231_11_doc_grant_security_tests
    tests/unit/stage231_11_doc_grant_security_tests.cpp
)
target_include_directories(stage231_11_doc_grant_security_tests PRIVATE guest-sdk/include)
target_link_libraries(stage231_11_doc_grant_security_tests PRIVATE winios_core)
winios_set_warnings(stage231_11_doc_grant_security_tests)
add_test(NAME stage231_11_doc_grant_security_tests COMMAND stage231_11_doc_grant_security_tests)

add_executable(stage231_12_launch_transaction_tests
    tests/unit/stage231_12_launch_transaction_tests.cpp
)
target_include_directories(stage231_12_launch_transaction_tests PRIVATE guest-sdk/include)
target_link_libraries(stage231_12_launch_transaction_tests PRIVATE winios_core)
winios_set_warnings(stage231_12_launch_transaction_tests)
add_test(NAME stage231_12_launch_transaction_tests COMMAND stage231_12_launch_transaction_tests)

add_executable(stage231_13_abi_conformance_tests
    tests/unit/stage231_13_abi_conformance_tests.cpp
)
target_include_directories(stage231_13_abi_conformance_tests PRIVATE include guest-sdk/include)
target_link_libraries(stage231_13_abi_conformance_tests PRIVATE winios_core)
winios_set_warnings(stage231_13_abi_conformance_tests)
add_test(NAME stage231_13_abi_conformance_tests COMMAND stage231_13_abi_conformance_tests)

add_executable(stage231_14_syscall_boundary_tests
    tests/unit/stage231_14_syscall_boundary_tests.cpp
)
target_include_directories(stage231_14_syscall_boundary_tests PRIVATE include guest-sdk/include)
target_link_libraries(stage231_14_syscall_boundary_tests PRIVATE winios_core)
winios_set_warnings(stage231_14_syscall_boundary_tests)
add_test(NAME stage231_14_syscall_boundary_tests COMMAND stage231_14_syscall_boundary_tests)

add_executable(stage231_15_macho_format_tests
    tests/unit/stage231_15_macho_format_tests.cpp
)
target_include_directories(stage231_15_macho_format_tests PRIVATE include guest-sdk/include)
target_link_libraries(stage231_15_macho_format_tests PRIVATE winios_core)
winios_set_warnings(stage231_15_macho_format_tests)
add_test(NAME stage231_15_macho_format_tests COMMAND stage231_15_macho_format_tests)

add_executable(stage231_16_reproducible_build_tests
    tests/unit/stage231_16_reproducible_build_tests.cpp
)
target_include_directories(stage231_16_reproducible_build_tests PRIVATE include guest-sdk/include)
target_link_libraries(stage231_16_reproducible_build_tests PRIVATE winios_core)
winios_set_warnings(stage231_16_reproducible_build_tests)
add_test(NAME stage231_16_reproducible_build_tests COMMAND stage231_16_reproducible_build_tests)

add_executable(stage231_17_cli_security_tests
    tests/unit/stage231_17_cli_security_tests.cpp
)
target_include_directories(stage231_17_cli_security_tests PRIVATE include guest-sdk/include)
target_link_libraries(stage231_17_cli_security_tests PRIVATE winios_core)
winios_set_warnings(stage231_17_cli_security_tests)
add_test(NAME stage231_17_cli_security_tests COMMAND stage231_17_cli_security_tests)

add_executable(stage231_18_generator_validation_tests
    tests/unit/stage231_18_generator_validation_tests.cpp
)
target_include_directories(stage231_18_generator_validation_tests PRIVATE include guest-sdk/include)
target_link_libraries(stage231_18_generator_validation_tests PRIVATE winios_core)
winios_set_warnings(stage231_18_generator_validation_tests)
add_test(NAME stage231_18_generator_validation_tests COMMAND stage231_18_generator_validation_tests)

add_executable(stage231_19_debugger_profiler_tests
    tests/unit/stage231_19_debugger_profiler_tests.cpp
)
target_include_directories(stage231_19_debugger_profiler_tests PRIVATE include guest-sdk/include)
target_link_libraries(stage231_19_debugger_profiler_tests PRIVATE winios_core)
winios_set_warnings(stage231_19_debugger_profiler_tests)
add_test(NAME stage231_19_debugger_profiler_tests COMMAND stage231_19_debugger_profiler_tests)

add_executable(stage231_20_resource_isolation_tests
    tests/unit/stage231_20_resource_isolation_tests.cpp
)
target_include_directories(stage231_20_resource_isolation_tests PRIVATE include guest-sdk/include)
target_link_libraries(stage231_20_resource_isolation_tests PRIVATE winios_core)
winios_set_warnings(stage231_20_resource_isolation_tests)
add_test(NAME stage231_20_resource_isolation_tests COMMAND stage231_20_resource_isolation_tests)

add_executable(stage231_21_e2e_ecosystem_tests
    tests/unit/stage231_21_e2e_ecosystem_tests.cpp
)
target_include_directories(stage231_21_e2e_ecosystem_tests PRIVATE include guest-sdk/include)
target_link_libraries(stage231_21_e2e_ecosystem_tests PRIVATE winios_core)
winios_set_warnings(stage231_21_e2e_ecosystem_tests)
add_test(NAME stage231_21_e2e_ecosystem_tests COMMAND stage231_21_e2e_ecosystem_tests)

add_executable(stage231_22_adversarial_suite_tests
    tests/unit/stage231_22_adversarial_suite_tests.cpp
)
target_include_directories(stage231_22_adversarial_suite_tests PRIVATE include guest-sdk/include)
target_link_libraries(stage231_22_adversarial_suite_tests PRIVATE winios_core)
winios_set_warnings(stage231_22_adversarial_suite_tests)
add_test(NAME stage231_22_adversarial_suite_tests COMMAND stage231_22_adversarial_suite_tests)

add_executable(stage232_4_asymmetric_signatures_tests
    tests/unit/stage232_4_asymmetric_signatures_tests.cpp
)
target_include_directories(stage232_4_asymmetric_signatures_tests PRIVATE include guest-sdk/include)
target_link_libraries(stage232_4_asymmetric_signatures_tests PRIVATE winios_core)
winios_set_warnings(stage232_4_asymmetric_signatures_tests)
add_test(NAME stage232_4_asymmetric_signatures_tests COMMAND stage232_4_asymmetric_signatures_tests)

add_executable(stage232_5_key_storage_tests
    tests/unit/stage232_5_key_storage_tests.cpp
)
target_include_directories(stage232_5_key_storage_tests PRIVATE include guest-sdk/include)
target_link_libraries(stage232_5_key_storage_tests PRIVATE winios_core)
winios_set_warnings(stage232_5_key_storage_tests)
add_test(NAME stage232_5_key_storage_tests COMMAND stage232_5_key_storage_tests)

add_executable(stage232_6_trust_store_tests
    tests/unit/stage232_6_trust_store_tests.cpp
)
target_include_directories(stage232_6_trust_store_tests PRIVATE include guest-sdk/include)
target_link_libraries(stage232_6_trust_store_tests PRIVATE winios_core)
winios_set_warnings(stage232_6_trust_store_tests)
add_test(NAME stage232_6_trust_store_tests COMMAND stage232_6_trust_store_tests)

add_executable(stage232_7_wiosauth_v2_tests
    tests/unit/stage232_7_wiosauth_v2_tests.cpp
)
target_include_directories(stage232_7_wiosauth_v2_tests PRIVATE include guest-sdk/include)
target_link_libraries(stage232_7_wiosauth_v2_tests PRIVATE winios_core)
winios_set_warnings(stage232_7_wiosauth_v2_tests)
add_test(NAME stage232_7_wiosauth_v2_tests COMMAND stage232_7_wiosauth_v2_tests)

add_executable(stage232_8_signing_cli_tests
    tests/unit/stage232_8_signing_cli_tests.cpp
)
target_include_directories(stage232_8_signing_cli_tests PRIVATE include guest-sdk/include)
target_link_libraries(stage232_8_signing_cli_tests PRIVATE winios_core)
winios_set_warnings(stage232_8_signing_cli_tests)
add_test(NAME stage232_8_signing_cli_tests COMMAND stage232_8_signing_cli_tests)

add_executable(stage232_9_canonical_package_tests
    tests/unit/stage232_9_canonical_package_tests.cpp
)
target_include_directories(stage232_9_canonical_package_tests PRIVATE include guest-sdk/include)
target_link_libraries(stage232_9_canonical_package_tests PRIVATE winios_core)
winios_set_warnings(stage232_9_canonical_package_tests)
add_test(NAME stage232_9_canonical_package_tests COMMAND stage232_9_canonical_package_tests)

add_executable(stage232_11_hardened_path_validator_tests
    tests/unit/stage232_11_hardened_path_validator_tests.cpp
)
target_include_directories(stage232_11_hardened_path_validator_tests PRIVATE include guest-sdk/include)
target_link_libraries(stage232_11_hardened_path_validator_tests PRIVATE winios_core)
winios_set_warnings(stage232_11_hardened_path_validator_tests)
add_test(NAME stage232_11_hardened_path_validator_tests COMMAND stage232_11_hardened_path_validator_tests)

add_executable(stage232_13_crash_recovery_tests
    tests/unit/stage232_13_crash_recovery_tests.cpp
)
target_include_directories(stage232_13_crash_recovery_tests PRIVATE include guest-sdk/include)
target_link_libraries(stage232_13_crash_recovery_tests PRIVATE winios_core)
winios_set_warnings(stage232_13_crash_recovery_tests)
add_test(NAME stage232_13_crash_recovery_tests COMMAND stage232_13_crash_recovery_tests)

add_executable(stage232_15_syscall_memory_tests
    tests/unit/stage232_15_syscall_memory_tests.cpp
)
target_include_directories(stage232_15_syscall_memory_tests PRIVATE include guest-sdk/include)
target_link_libraries(stage232_15_syscall_memory_tests PRIVATE winios_core)
winios_set_warnings(stage232_15_syscall_memory_tests)
add_test(NAME stage232_15_syscall_memory_tests COMMAND stage232_15_syscall_memory_tests)

add_executable(stage232_16_process_capability_tests
    tests/unit/stage232_16_process_capability_tests.cpp
)
target_include_directories(stage232_16_process_capability_tests PRIVATE include guest-sdk/include)
target_link_libraries(stage232_16_process_capability_tests PRIVATE winios_core)
winios_set_warnings(stage232_16_process_capability_tests)
add_test(NAME stage232_16_process_capability_tests COMMAND stage232_16_process_capability_tests)

add_executable(stage232_17_document_security_tests
    tests/unit/stage232_17_document_security_tests.cpp
)
target_include_directories(stage232_17_document_security_tests PRIVATE include guest-sdk/include)
target_link_libraries(stage232_17_document_security_tests PRIVATE winios_core)
winios_set_warnings(stage232_17_document_security_tests)
add_test(NAME stage232_17_document_security_tests COMMAND stage232_17_document_security_tests)

add_executable(stage232_18_launch_transaction_tests
    tests/unit/stage232_18_launch_transaction_tests.cpp
)
target_include_directories(stage232_18_launch_transaction_tests PRIVATE include guest-sdk/include)
target_link_libraries(stage232_18_launch_transaction_tests PRIVATE winios_core)
winios_set_warnings(stage232_18_launch_transaction_tests)
add_test(NAME stage232_18_launch_transaction_tests COMMAND stage232_18_launch_transaction_tests)

add_executable(stage232_19_macho_wx_tests
    tests/unit/stage232_19_macho_wx_tests.cpp
)
target_include_directories(stage232_19_macho_wx_tests PRIVATE include guest-sdk/include)
target_link_libraries(stage232_19_macho_wx_tests PRIVATE winios_core)
winios_set_warnings(stage232_19_macho_wx_tests)
add_test(NAME stage232_19_macho_wx_tests COMMAND stage232_19_macho_wx_tests)

add_executable(stage232_20_build_signing_pipeline_tests
    tests/unit/stage232_20_build_signing_pipeline_tests.cpp
)
target_include_directories(stage232_20_build_signing_pipeline_tests PRIVATE include guest-sdk/include)
target_link_libraries(stage232_20_build_signing_pipeline_tests PRIVATE winios_core)
winios_set_warnings(stage232_20_build_signing_pipeline_tests)
add_test(NAME stage232_20_build_signing_pipeline_tests COMMAND stage232_20_build_signing_pipeline_tests)

add_executable(stage232_21_e2e_workflow_tests
    tests/unit/stage232_21_e2e_workflow_tests.cpp
)
target_include_directories(stage232_21_e2e_workflow_tests PRIVATE include guest-sdk/include)
target_link_libraries(stage232_21_e2e_workflow_tests PRIVATE winios_core)
winios_set_warnings(stage232_21_e2e_workflow_tests)
add_test(NAME stage232_21_e2e_workflow_tests COMMAND stage232_21_e2e_workflow_tests)

add_executable(stage232_22_adversarial_security_tests
    tests/unit/stage232_22_adversarial_security_tests.cpp
)
target_include_directories(stage232_22_adversarial_security_tests PRIVATE include guest-sdk/include)
target_link_libraries(stage232_22_adversarial_security_tests PRIVATE winios_core)
winios_set_warnings(stage232_22_adversarial_security_tests)
add_test(NAME stage232_22_adversarial_security_tests COMMAND stage232_22_adversarial_security_tests)

# --- Campaign 233 ---
add_executable(stage233_3_ed25519_conformance_tests
    tests/unit/stage233_3_ed25519_conformance_tests.cpp
)
target_include_directories(stage233_3_ed25519_conformance_tests PRIVATE include guest-sdk/include src)
target_link_libraries(stage233_3_ed25519_conformance_tests PRIVATE winios_core)
winios_set_warnings(stage233_3_ed25519_conformance_tests)
add_test(NAME stage233_3_ed25519_conformance_tests COMMAND stage233_3_ed25519_conformance_tests)

add_executable(stage233_5_keystore_security_tests
    tests/unit/stage233_5_keystore_security_tests.cpp
)
target_include_directories(stage233_5_keystore_security_tests PRIVATE include guest-sdk/include src)
target_link_libraries(stage233_5_keystore_security_tests PRIVATE winios_core)
winios_set_warnings(stage233_5_keystore_security_tests)
add_test(NAME stage233_5_keystore_security_tests COMMAND stage233_5_keystore_security_tests)

add_executable(stage233_6_trust_chain_tests
    tests/unit/stage233_6_trust_chain_tests.cpp
)
target_include_directories(stage233_6_trust_chain_tests PRIVATE include guest-sdk/include src)
target_link_libraries(stage233_6_trust_chain_tests PRIVATE winios_core)
winios_set_warnings(stage233_6_trust_chain_tests)
add_test(NAME stage233_6_trust_chain_tests COMMAND stage233_6_trust_chain_tests)

add_executable(stage233_7_wiosauth_conformance_tests
    tests/unit/stage233_7_wiosauth_conformance_tests.cpp
)
target_include_directories(stage233_7_wiosauth_conformance_tests PRIVATE include guest-sdk/include src)
target_link_libraries(stage233_7_wiosauth_conformance_tests PRIVATE winios_core)
winios_set_warnings(stage233_7_wiosauth_conformance_tests)
add_test(NAME stage233_7_wiosauth_conformance_tests COMMAND stage233_7_wiosauth_conformance_tests)

add_executable(stage233_8_key_rotation_revocation_tests
    tests/unit/stage233_8_key_rotation_revocation_tests.cpp
)
target_include_directories(stage233_8_key_rotation_revocation_tests PRIVATE include guest-sdk/include src)
target_link_libraries(stage233_8_key_rotation_revocation_tests PRIVATE winios_core)
winios_set_warnings(stage233_8_key_rotation_revocation_tests)
add_test(NAME stage233_8_key_rotation_revocation_tests COMMAND stage233_8_key_rotation_revocation_tests)

add_executable(stage233_9_parser_canonicalization_tests
    tests/unit/stage233_9_parser_canonicalization_tests.cpp
)
target_include_directories(stage233_9_parser_canonicalization_tests PRIVATE include guest-sdk/include src)
target_link_libraries(stage233_9_parser_canonicalization_tests PRIVATE winios_core)
winios_set_warnings(stage233_9_parser_canonicalization_tests)
add_test(NAME stage233_9_parser_canonicalization_tests COMMAND stage233_9_parser_canonicalization_tests)

add_executable(stage233_11_hostile_filesystem_tests
    tests/unit/stage233_11_hostile_filesystem_tests.cpp
)
target_include_directories(stage233_11_hostile_filesystem_tests PRIVATE include guest-sdk/include src)
target_link_libraries(stage233_11_hostile_filesystem_tests PRIVATE winios_core)
winios_set_warnings(stage233_11_hostile_filesystem_tests)
add_test(NAME stage233_11_hostile_filesystem_tests COMMAND stage233_11_hostile_filesystem_tests)

add_executable(stage233_13_wal_durability_tests
    tests/unit/stage233_13_wal_durability_tests.cpp
)
target_include_directories(stage233_13_wal_durability_tests PRIVATE include guest-sdk/include src)
target_link_libraries(stage233_13_wal_durability_tests PRIVATE winios_core)
winios_set_warnings(stage233_13_wal_durability_tests)
add_test(NAME stage233_13_wal_durability_tests COMMAND stage233_13_wal_durability_tests)

add_executable(stage233_15_syscall_adversarial_tests
    tests/unit/stage233_15_syscall_adversarial_tests.cpp
)
target_include_directories(stage233_15_syscall_adversarial_tests PRIVATE include guest-sdk/include src)
target_link_libraries(stage233_15_syscall_adversarial_tests PRIVATE winios_core)
winios_set_warnings(stage233_15_syscall_adversarial_tests)
add_test(NAME stage233_15_syscall_adversarial_tests COMMAND stage233_15_syscall_adversarial_tests)

add_executable(stage233_16_ipc_anti_replay_tests
    tests/unit/stage233_16_ipc_anti_replay_tests.cpp
)
target_include_directories(stage233_16_ipc_anti_replay_tests PRIVATE include guest-sdk/include src)
target_link_libraries(stage233_16_ipc_anti_replay_tests PRIVATE winios_core)
winios_set_warnings(stage233_16_ipc_anti_replay_tests)
add_test(NAME stage233_16_ipc_anti_replay_tests COMMAND stage233_16_ipc_anti_replay_tests)

add_executable(stage233_17_document_stream_race_tests
    tests/unit/stage233_17_document_stream_race_tests.cpp
)
target_include_directories(stage233_17_document_stream_race_tests PRIVATE include guest-sdk/include src)
target_link_libraries(stage233_17_document_stream_race_tests PRIVATE winios_core)
winios_set_warnings(stage233_17_document_stream_race_tests)
add_test(NAME stage233_17_document_stream_race_tests COMMAND stage233_17_document_stream_race_tests)

add_executable(stage233_18_launch_resource_tests
    tests/unit/stage233_18_launch_resource_tests.cpp
)
target_include_directories(stage233_18_launch_resource_tests PRIVATE include guest-sdk/include src)
target_link_libraries(stage233_18_launch_resource_tests PRIVATE winios_core)
winios_set_warnings(stage233_18_launch_resource_tests)
add_test(NAME stage233_18_launch_resource_tests COMMAND stage233_18_launch_resource_tests)

add_executable(stage233_19_macho_loader_tests
    tests/unit/stage233_19_macho_loader_tests.cpp
)
target_include_directories(stage233_19_macho_loader_tests PRIVATE include guest-sdk/include src)
target_link_libraries(stage233_19_macho_loader_tests PRIVATE winios_core)
winios_set_warnings(stage233_19_macho_loader_tests)
add_test(NAME stage233_19_macho_loader_tests COMMAND stage233_19_macho_loader_tests)

add_executable(stage233_20_security_fuzzing_tests
    tests/unit/stage233_20_security_fuzzing_tests.cpp
)
target_include_directories(stage233_20_security_fuzzing_tests PRIVATE include guest-sdk/include src)
target_link_libraries(stage233_20_security_fuzzing_tests PRIVATE winios_core)
winios_set_warnings(stage233_20_security_fuzzing_tests)
add_test(NAME stage233_20_security_fuzzing_tests COMMAND stage233_20_security_fuzzing_tests)

add_executable(stage233_21_e2e_security_workflow_tests
    tests/unit/stage233_21_e2e_security_workflow_tests.cpp
)
target_include_directories(stage233_21_e2e_security_workflow_tests PRIVATE include guest-sdk/include src)
target_link_libraries(stage233_21_e2e_security_workflow_tests PRIVATE winios_core)
winios_set_warnings(stage233_21_e2e_security_workflow_tests)
add_test(NAME stage233_21_e2e_security_workflow_tests COMMAND stage233_21_e2e_security_workflow_tests)

# --- Campaign 234 ---
add_executable(stage234_2_ed25519_cross_validation_tests
    tests/unit/stage234_2_ed25519_cross_validation_tests.cpp
)
target_include_directories(stage234_2_ed25519_cross_validation_tests PRIVATE include guest-sdk/include src)
target_link_libraries(stage234_2_ed25519_cross_validation_tests PRIVATE winios_core)
winios_set_warnings(stage234_2_ed25519_cross_validation_tests)
add_test(NAME stage234_2_ed25519_cross_validation_tests COMMAND stage234_2_ed25519_cross_validation_tests)

add_executable(stage234_3_ed25519_negative_tests
    tests/unit/stage234_3_ed25519_negative_tests.cpp
)
target_include_directories(stage234_3_ed25519_negative_tests PRIVATE include guest-sdk/include src)
target_link_libraries(stage234_3_ed25519_negative_tests PRIVATE winios_core)
winios_set_warnings(stage234_3_ed25519_negative_tests)
add_test(NAME stage234_3_ed25519_negative_tests COMMAND stage234_3_ed25519_negative_tests)

add_executable(stage234_4_secret_memory_tests
    tests/unit/stage234_4_secret_memory_tests.cpp
)
target_include_directories(stage234_4_secret_memory_tests PRIVATE include guest-sdk/include src)
target_link_libraries(stage234_4_secret_memory_tests PRIVATE winios_core)
winios_set_warnings(stage234_4_secret_memory_tests)
add_test(NAME stage234_4_secret_memory_tests COMMAND stage234_4_secret_memory_tests)

add_executable(stage234_5_constant_time_tests
    tests/unit/stage234_5_constant_time_tests.cpp
)
target_include_directories(stage234_5_constant_time_tests PRIVATE include guest-sdk/include src)
target_link_libraries(stage234_5_constant_time_tests PRIVATE winios_core)
winios_set_warnings(stage234_5_constant_time_tests)
add_test(NAME stage234_5_constant_time_tests COMMAND stage234_5_constant_time_tests)

add_executable(stage234_6_keystore_threat_tests
    tests/unit/stage234_6_keystore_threat_tests.cpp
)
target_include_directories(stage234_6_keystore_threat_tests PRIVATE include guest-sdk/include src)
target_link_libraries(stage234_6_keystore_threat_tests PRIVATE winios_core)
winios_set_warnings(stage234_6_keystore_threat_tests)
add_test(NAME stage234_6_keystore_threat_tests COMMAND stage234_6_keystore_threat_tests)

add_executable(stage234_7_trust_chain_adversarial_tests
    tests/unit/stage234_7_trust_chain_adversarial_tests.cpp
)
target_include_directories(stage234_7_trust_chain_adversarial_tests PRIVATE include guest-sdk/include src)
target_link_libraries(stage234_7_trust_chain_adversarial_tests PRIVATE winios_core)
winios_set_warnings(stage234_7_trust_chain_adversarial_tests)
add_test(NAME stage234_7_trust_chain_adversarial_tests COMMAND stage234_7_trust_chain_adversarial_tests)

add_executable(stage234_8_wiosauth_coverage_tests
    tests/unit/stage234_8_wiosauth_coverage_tests.cpp
)
target_include_directories(stage234_8_wiosauth_coverage_tests PRIVATE include guest-sdk/include src)
target_link_libraries(stage234_8_wiosauth_coverage_tests PRIVATE winios_core)
winios_set_warnings(stage234_8_wiosauth_coverage_tests)
add_test(NAME stage234_8_wiosauth_coverage_tests COMMAND stage234_8_wiosauth_coverage_tests)

add_executable(stage234_9_package_parser_limits_tests
    tests/unit/stage234_9_package_parser_limits_tests.cpp
)
target_include_directories(stage234_9_package_parser_limits_tests PRIVATE include guest-sdk/include src)
target_link_libraries(stage234_9_package_parser_limits_tests PRIVATE winios_core)
winios_set_warnings(stage234_9_package_parser_limits_tests)
add_test(NAME stage234_9_package_parser_limits_tests COMMAND stage234_9_package_parser_limits_tests)

add_executable(stage234_11_filesystem_race_tests
    tests/unit/stage234_11_filesystem_race_tests.cpp
)
target_include_directories(stage234_11_filesystem_race_tests PRIVATE include guest-sdk/include src)
target_link_libraries(stage234_11_filesystem_race_tests PRIVATE winios_core)
winios_set_warnings(stage234_11_filesystem_race_tests)
add_test(NAME stage234_11_filesystem_race_tests COMMAND stage234_11_filesystem_race_tests)

add_executable(stage234_12_wal_state_machine_audit_tests
    tests/unit/stage234_12_wal_state_machine_audit_tests.cpp
)
target_include_directories(stage234_12_wal_state_machine_audit_tests PRIVATE include guest-sdk/include src)
target_link_libraries(stage234_12_wal_state_machine_audit_tests PRIVATE winios_core)
winios_set_warnings(stage234_12_wal_state_machine_audit_tests)
add_test(NAME stage234_12_wal_state_machine_audit_tests COMMAND stage234_12_wal_state_machine_audit_tests)

add_executable(stage234_14_wal_recovery_adversarial_tests
    tests/unit/stage234_14_wal_recovery_adversarial_tests.cpp
)
target_include_directories(stage234_14_wal_recovery_adversarial_tests PRIVATE include guest-sdk/include src)
target_link_libraries(stage234_14_wal_recovery_adversarial_tests PRIVATE winios_core)
winios_set_warnings(stage234_14_wal_recovery_adversarial_tests)
add_test(NAME stage234_14_wal_recovery_adversarial_tests COMMAND stage234_14_wal_recovery_adversarial_tests)

add_executable(stage234_16_syscall_matrix_tests
    tests/unit/stage234_16_syscall_matrix_tests.cpp
)
target_include_directories(stage234_16_syscall_matrix_tests PRIVATE include guest-sdk/include src)
target_link_libraries(stage234_16_syscall_matrix_tests PRIVATE winios_core)
winios_set_warnings(stage234_16_syscall_matrix_tests)
add_test(NAME stage234_16_syscall_matrix_tests COMMAND stage234_16_syscall_matrix_tests)

add_executable(stage234_17_ipc_concurrency_tests
    tests/unit/stage234_17_ipc_concurrency_tests.cpp
)
target_include_directories(stage234_17_ipc_concurrency_tests PRIVATE include guest-sdk/include src)
target_link_libraries(stage234_17_ipc_concurrency_tests PRIVATE winios_core)
winios_set_warnings(stage234_17_ipc_concurrency_tests)
add_test(NAME stage234_17_ipc_concurrency_tests COMMAND stage234_17_ipc_concurrency_tests)

add_executable(stage234_18_document_grant_lifetime_tests
    tests/unit/stage234_18_document_grant_lifetime_tests.cpp
)
target_include_directories(stage234_18_document_grant_lifetime_tests PRIVATE include guest-sdk/include src)
target_link_libraries(stage234_18_document_grant_lifetime_tests PRIVATE winios_core)
winios_set_warnings(stage234_18_document_grant_lifetime_tests)
add_test(NAME stage234_18_document_grant_lifetime_tests COMMAND stage234_18_document_grant_lifetime_tests)

add_executable(stage234_19_launch_transaction_tests
    tests/unit/stage234_19_launch_transaction_tests.cpp
)
target_include_directories(stage234_19_launch_transaction_tests PRIVATE include guest-sdk/include src)
target_link_libraries(stage234_19_launch_transaction_tests PRIVATE winios_core)
winios_set_warnings(stage234_19_launch_transaction_tests)
add_test(NAME stage234_19_launch_transaction_tests COMMAND stage234_19_launch_transaction_tests)

add_executable(stage234_20_macho_mapping_tests
    tests/unit/stage234_20_macho_mapping_tests.cpp
)
target_include_directories(stage234_20_macho_mapping_tests PRIVATE include guest-sdk/include src)
target_link_libraries(stage234_20_macho_mapping_tests PRIVATE winios_core)
winios_set_warnings(stage234_20_macho_mapping_tests)
add_test(NAME stage234_20_macho_mapping_tests COMMAND stage234_20_macho_mapping_tests)

add_executable(stage234_21_fuzzing_infrastructure_tests
    tests/unit/stage234_21_fuzzing_infrastructure_tests.cpp
)
target_include_directories(stage234_21_fuzzing_infrastructure_tests PRIVATE include guest-sdk/include src)
target_link_libraries(stage234_21_fuzzing_infrastructure_tests PRIVATE winios_core)
winios_set_warnings(stage234_21_fuzzing_infrastructure_tests)
add_test(NAME stage234_21_fuzzing_infrastructure_tests COMMAND stage234_21_fuzzing_infrastructure_tests)

add_executable(stage234_22_cross_subsystem_integration_tests
    tests/unit/stage234_22_cross_subsystem_integration_tests.cpp
)
target_include_directories(stage234_22_cross_subsystem_integration_tests PRIVATE include guest-sdk/include src)
target_link_libraries(stage234_22_cross_subsystem_integration_tests PRIVATE winios_core)
winios_set_warnings(stage234_22_cross_subsystem_integration_tests)
add_test(NAME stage234_22_cross_subsystem_integration_tests COMMAND stage234_22_cross_subsystem_integration_tests)

# -----------------------------------------------------------------------------
# Campaign 235: Constant-Time Cryptography & Hardened Filesystem Confinement
# -----------------------------------------------------------------------------
add_executable(stage235_3_constant_time_scalar_tests
    tests/unit/stage235_3_constant_time_scalar_tests.cpp
)
target_include_directories(stage235_3_constant_time_scalar_tests PRIVATE include guest-sdk/include src)
target_link_libraries(stage235_3_constant_time_scalar_tests PRIVATE winios_core)
winios_set_warnings(stage235_3_constant_time_scalar_tests)
add_test(NAME stage235_3_constant_time_scalar_tests COMMAND stage235_3_constant_time_scalar_tests)

add_executable(stage235_4_ed25519_differential_tests
    tests/unit/stage235_4_ed25519_differential_tests.cpp
)
target_include_directories(stage235_4_ed25519_differential_tests PRIVATE include guest-sdk/include src)
target_link_libraries(stage235_4_ed25519_differential_tests PRIVATE winios_core)
winios_set_warnings(stage235_4_ed25519_differential_tests)
add_test(NAME stage235_4_ed25519_differential_tests COMMAND stage235_4_ed25519_differential_tests)

add_executable(stage235_5_timing_evidence_tests
    tests/unit/stage235_5_timing_evidence_tests.cpp
)
target_include_directories(stage235_5_timing_evidence_tests PRIVATE include guest-sdk/include src)
target_link_libraries(stage235_5_timing_evidence_tests PRIVATE winios_core)
winios_set_warnings(stage235_5_timing_evidence_tests)
add_test(NAME stage235_5_timing_evidence_tests COMMAND stage235_5_timing_evidence_tests)
set_tests_properties(stage235_5_timing_evidence_tests PROPERTIES TIMEOUT 180)

add_executable(stage235_6_secret_lifetime_tests
    tests/unit/stage235_6_secret_lifetime_tests.cpp
)
target_include_directories(stage235_6_secret_lifetime_tests PRIVATE include guest-sdk/include src)
target_link_libraries(stage235_6_secret_lifetime_tests PRIVATE winios_core)
winios_set_warnings(stage235_6_secret_lifetime_tests)
add_test(NAME stage235_6_secret_lifetime_tests COMMAND stage235_6_secret_lifetime_tests)

add_executable(stage235_9_filesystem_race_tests
    tests/unit/stage235_9_filesystem_race_tests.cpp
)
target_include_directories(stage235_9_filesystem_race_tests PRIVATE include guest-sdk/include src)
target_link_libraries(stage235_9_filesystem_race_tests PRIVATE winios_core)
winios_set_warnings(stage235_9_filesystem_race_tests)
add_test(NAME stage235_9_filesystem_race_tests COMMAND stage235_9_filesystem_race_tests)

add_executable(stage235_11_installer_confinement_tests
    tests/unit/stage235_11_installer_confinement_tests.cpp
)
target_include_directories(stage235_11_installer_confinement_tests PRIVATE include guest-sdk/include src)
target_link_libraries(stage235_11_installer_confinement_tests PRIVATE winios_core)
winios_set_warnings(stage235_11_installer_confinement_tests)
add_test(NAME stage235_11_installer_confinement_tests COMMAND stage235_11_installer_confinement_tests)

add_executable(stage235_12_wal_revalidation_tests
    tests/unit/stage235_12_wal_revalidation_tests.cpp
)
target_include_directories(stage235_12_wal_revalidation_tests PRIVATE include guest-sdk/include src)
target_link_libraries(stage235_12_wal_revalidation_tests PRIVATE winios_core)
winios_set_warnings(stage235_12_wal_revalidation_tests)
add_test(NAME stage235_12_wal_revalidation_tests COMMAND stage235_12_wal_revalidation_tests)

add_executable(stage235_14_guest_memory_mapping_tests
    tests/unit/stage235_14_guest_memory_mapping_tests.cpp
)
target_include_directories(stage235_14_guest_memory_mapping_tests PRIVATE include guest-sdk/include src)
target_link_libraries(stage235_14_guest_memory_mapping_tests PRIVATE winios_core)
winios_set_warnings(stage235_14_guest_memory_mapping_tests)
add_test(NAME stage235_14_guest_memory_mapping_tests COMMAND stage235_14_guest_memory_mapping_tests)

add_executable(stage235_15_syscall_completeness_tests
    tests/unit/stage235_15_syscall_completeness_tests.cpp
)
target_include_directories(stage235_15_syscall_completeness_tests PRIVATE include guest-sdk/include src)
target_link_libraries(stage235_15_syscall_completeness_tests PRIVATE winios_core)
winios_set_warnings(stage235_15_syscall_completeness_tests)
add_test(NAME stage235_15_syscall_completeness_tests COMMAND stage235_15_syscall_completeness_tests)

add_executable(stage235_16_ipc_identity_tests
    tests/unit/stage235_16_ipc_identity_tests.cpp
)
target_include_directories(stage235_16_ipc_identity_tests PRIVATE include guest-sdk/include src)
target_link_libraries(stage235_16_ipc_identity_tests PRIVATE winios_core)
winios_set_warnings(stage235_16_ipc_identity_tests)
add_test(NAME stage235_16_ipc_identity_tests COMMAND stage235_16_ipc_identity_tests)

add_executable(stage235_17_document_concurrency_tests
    tests/unit/stage235_17_document_concurrency_tests.cpp
)
target_include_directories(stage235_17_document_concurrency_tests PRIVATE include guest-sdk/include src)
target_link_libraries(stage235_17_document_concurrency_tests PRIVATE winios_core)
winios_set_warnings(stage235_17_document_concurrency_tests)
add_test(NAME stage235_17_document_concurrency_tests COMMAND stage235_17_document_concurrency_tests)

add_executable(stage235_18_launch_ownership_tests
    tests/unit/stage235_18_launch_ownership_tests.cpp
)
target_include_directories(stage235_18_launch_ownership_tests PRIVATE include guest-sdk/include src)
target_link_libraries(stage235_18_launch_ownership_tests PRIVATE winios_core)
winios_set_warnings(stage235_18_launch_ownership_tests)
add_test(NAME stage235_18_launch_ownership_tests COMMAND stage235_18_launch_ownership_tests)

add_executable(stage235_19_macho_wx_tests
    tests/unit/stage235_19_macho_wx_tests.cpp
)
target_include_directories(stage235_19_macho_wx_tests PRIVATE include guest-sdk/include src)
target_link_libraries(stage235_19_macho_wx_tests PRIVATE winios_core)
winios_set_warnings(stage235_19_macho_wx_tests)
add_test(NAME stage235_19_macho_wx_tests COMMAND stage235_19_macho_wx_tests)

add_executable(stage235_20_fuzzing_tests
    tests/unit/stage235_20_fuzzing_tests.cpp
)
target_include_directories(stage235_20_fuzzing_tests PRIVATE include guest-sdk/include src)
target_link_libraries(stage235_20_fuzzing_tests PRIVATE winios_core)
winios_set_warnings(stage235_20_fuzzing_tests)
add_test(NAME stage235_20_fuzzing_tests COMMAND stage235_20_fuzzing_tests)

add_executable(stage235_21_security_integration_tests
    tests/unit/stage235_21_security_integration_tests.cpp
)
target_include_directories(stage235_21_security_integration_tests PRIVATE include guest-sdk/include src)
target_link_libraries(stage235_21_security_integration_tests PRIVATE winios_core)
winios_set_warnings(stage235_21_security_integration_tests)
add_test(NAME stage235_21_security_integration_tests COMMAND stage235_21_security_integration_tests)

# -----------------------------------------------------------------------------
# Campaign 238 Tests: Post-Closure Correctness & Hardening Suites
# -----------------------------------------------------------------------------
add_executable(stage238_3_assertion_framework_tests
    tests/unit/stage238_3_assertion_framework_tests.cpp
)
target_include_directories(stage238_3_assertion_framework_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage238_3_assertion_framework_tests PRIVATE winios_core)
winios_set_warnings(stage238_3_assertion_framework_tests)
add_test(NAME stage238_3_assertion_framework_tests COMMAND stage238_3_assertion_framework_tests)

add_executable(stage238_5_syscall508_adversarial_tests
    tests/unit/stage238_5_syscall508_adversarial_tests.cpp
)
target_include_directories(stage238_5_syscall508_adversarial_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage238_5_syscall508_adversarial_tests PRIVATE winios_core)
winios_set_warnings(stage238_5_syscall508_adversarial_tests)
add_test(NAME stage238_5_syscall508_adversarial_tests COMMAND stage238_5_syscall508_adversarial_tests)

add_executable(stage238_6_window_creation_pointer_safety_tests
    tests/unit/stage238_6_window_creation_pointer_safety_tests.cpp
)
target_include_directories(stage238_6_window_creation_pointer_safety_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage238_6_window_creation_pointer_safety_tests PRIVATE winios_core)
winios_set_warnings(stage238_6_window_creation_pointer_safety_tests)
add_test(NAME stage238_6_window_creation_pointer_safety_tests COMMAND stage238_6_window_creation_pointer_safety_tests)

add_executable(stage238_7_address_space_policy_tests
    tests/unit/stage238_7_address_space_policy_tests.cpp
)
target_include_directories(stage238_7_address_space_policy_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage238_7_address_space_policy_tests PRIVATE winios_core)
winios_set_warnings(stage238_7_address_space_policy_tests)
add_test(NAME stage238_7_address_space_policy_tests COMMAND stage238_7_address_space_policy_tests)

add_executable(stage238_9_ui_rendering_correctness_tests
    tests/unit/stage238_9_ui_rendering_correctness_tests.cpp
    guest-sdk/lib/winios_runtime.c
)
target_compile_definitions(stage238_9_ui_rendering_correctness_tests PRIVATE WINIOS_HOST_TEST_OVERRIDE=1)
target_include_directories(stage238_9_ui_rendering_correctness_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage238_9_ui_rendering_correctness_tests PRIVATE winios_core)
winios_set_warnings(stage238_9_ui_rendering_correctness_tests)
add_test(NAME stage238_9_ui_rendering_correctness_tests COMMAND stage238_9_ui_rendering_correctness_tests)

add_executable(stage238_11_session_parser_adversarial_tests
    tests/unit/stage238_11_session_parser_adversarial_tests.cpp
)
target_include_directories(stage238_11_session_parser_adversarial_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage238_11_session_parser_adversarial_tests PRIVATE winios_core)
winios_set_warnings(stage238_11_session_parser_adversarial_tests)
add_test(NAME stage238_11_session_parser_adversarial_tests COMMAND stage238_11_session_parser_adversarial_tests)

add_executable(stage238_13_ipc_concurrency_anti_replay_tests
    tests/unit/stage238_13_ipc_concurrency_anti_replay_tests.cpp
)
target_include_directories(stage238_13_ipc_concurrency_anti_replay_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage238_13_ipc_concurrency_anti_replay_tests PRIVATE winios_core)
winios_set_warnings(stage238_13_ipc_concurrency_anti_replay_tests)
add_test(NAME stage238_13_ipc_concurrency_anti_replay_tests COMMAND stage238_13_ipc_concurrency_anti_replay_tests)

add_executable(stage238_15_filesystem_confinement_adversarial_tests
    tests/unit/stage238_15_filesystem_confinement_adversarial_tests.cpp
)
target_include_directories(stage238_15_filesystem_confinement_adversarial_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage238_15_filesystem_confinement_adversarial_tests PRIVATE winios_core)
winios_set_warnings(stage238_15_filesystem_confinement_adversarial_tests)
add_test(NAME stage238_15_filesystem_confinement_adversarial_tests COMMAND stage238_15_filesystem_confinement_adversarial_tests)

add_executable(stage238_16_wal_durability_crash_recovery_tests
    tests/unit/stage238_16_wal_durability_crash_recovery_tests.cpp
)
target_include_directories(stage238_16_wal_durability_crash_recovery_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage238_16_wal_durability_crash_recovery_tests PRIVATE winios_core)
winios_set_warnings(stage238_16_wal_durability_crash_recovery_tests)
add_test(NAME stage238_16_wal_durability_crash_recovery_tests COMMAND stage238_16_wal_durability_crash_recovery_tests)

# -----------------------------------------------------------------------------
# Campaign 239 Tests: Guest Application Runtime V3, Lifecycle & Reliability
# -----------------------------------------------------------------------------
add_executable(stage239_3_runtime_lifecycle_state_machine_tests
    tests/unit/stage239_3_runtime_lifecycle_state_machine_tests.cpp
)
target_include_directories(stage239_3_runtime_lifecycle_state_machine_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage239_3_runtime_lifecycle_state_machine_tests PRIVATE winios_core)
winios_set_warnings(stage239_3_runtime_lifecycle_state_machine_tests)
add_test(NAME stage239_3_runtime_lifecycle_state_machine_tests COMMAND stage239_3_runtime_lifecycle_state_machine_tests)

add_executable(stage239_7_abi_negotiation_conformance_tests
    tests/unit/stage239_7_abi_negotiation_conformance_tests.cpp
)
target_include_directories(stage239_7_abi_negotiation_conformance_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage239_7_abi_negotiation_conformance_tests PRIVATE winios_core)
winios_set_warnings(stage239_7_abi_negotiation_conformance_tests)
add_test(NAME stage239_7_abi_negotiation_conformance_tests COMMAND stage239_7_abi_negotiation_conformance_tests)

add_executable(stage239_8_syscall_registry_contract_tests
    tests/unit/stage239_8_syscall_registry_contract_tests.cpp
)
target_include_directories(stage239_8_syscall_registry_contract_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage239_8_syscall_registry_contract_tests PRIVATE winios_core)
winios_set_warnings(stage239_8_syscall_registry_contract_tests)
add_test(NAME stage239_8_syscall_registry_contract_tests COMMAND stage239_8_syscall_registry_contract_tests)

add_executable(stage239_13_resource_budget_tests
    tests/unit/stage239_13_resource_budget_tests.cpp
)
target_include_directories(stage239_13_resource_budget_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage239_13_resource_budget_tests PRIVATE winios_core)
winios_set_warnings(stage239_13_resource_budget_tests)
add_test(NAME stage239_13_resource_budget_tests COMMAND stage239_13_resource_budget_tests)

add_executable(stage239_21_multi_app_workload_tests
    tests/unit/stage239_21_multi_app_workload_tests.cpp
)
target_include_directories(stage239_21_multi_app_workload_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage239_21_multi_app_workload_tests PRIVATE winios_core)
winios_set_warnings(stage239_21_multi_app_workload_tests)
add_test(NAME stage239_21_multi_app_workload_tests COMMAND stage239_21_multi_app_workload_tests)

# -----------------------------------------------------------------------------
# Campaign 240 Tests: ARM64 Guest Execution, Mach-O Conformance & Runtime Validation
# -----------------------------------------------------------------------------
add_executable(stage240_2_macho_loader_conformance_tests
    tests/unit/stage240_2_macho_loader_conformance_tests.cpp
)
target_include_directories(stage240_2_macho_loader_conformance_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage240_2_macho_loader_conformance_tests PRIVATE winios_core)
winios_set_warnings(stage240_2_macho_loader_conformance_tests)
add_test(NAME stage240_2_macho_loader_conformance_tests COMMAND stage240_2_macho_loader_conformance_tests)

add_executable(stage240_5_arm64_instruction_execution_tests
    tests/unit/stage240_5_arm64_instruction_execution_tests.cpp
)
target_include_directories(stage240_5_arm64_instruction_execution_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage240_5_arm64_instruction_execution_tests PRIVATE winios_core)
winios_set_warnings(stage240_5_arm64_instruction_execution_tests)
add_test(NAME stage240_5_arm64_instruction_execution_tests COMMAND stage240_5_arm64_instruction_execution_tests)

add_executable(stage240_15_compiled_guest_workload_tests
    tests/unit/stage240_15_compiled_guest_workload_tests.cpp
)
target_include_directories(stage240_15_compiled_guest_workload_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage240_15_compiled_guest_workload_tests PRIVATE winios_core)
winios_set_warnings(stage240_15_compiled_guest_workload_tests)
add_test(NAME stage240_15_compiled_guest_workload_tests COMMAND stage240_15_compiled_guest_workload_tests)

add_executable(stage240_19_multi_app_runtime_tests
    tests/unit/stage240_19_multi_app_runtime_tests.cpp
)
target_include_directories(stage240_19_multi_app_runtime_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage240_19_multi_app_runtime_tests PRIVATE winios_core)
winios_set_warnings(stage240_19_multi_app_runtime_tests)
add_test(NAME stage240_19_multi_app_runtime_tests COMMAND stage240_19_multi_app_runtime_tests)

add_executable(stage240_21_adversarial_and_deterministic_tests
    tests/unit/stage240_21_adversarial_and_deterministic_tests.cpp
)
target_include_directories(stage240_21_adversarial_and_deterministic_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage240_21_adversarial_and_deterministic_tests PRIVATE winios_core)
winios_set_warnings(stage240_21_adversarial_and_deterministic_tests)
add_test(NAME stage240_21_adversarial_and_deterministic_tests COMMAND stage240_21_adversarial_and_deterministic_tests)

# -----------------------------------------------------------------------------
# Campaign 241 Tests: Conformance Verification, Mach-O Hardening & Replay Evidence
# -----------------------------------------------------------------------------
add_executable(stage241_3_integer_control_flow_conformance_tests
    tests/unit/stage241_3_integer_control_flow_conformance_tests.cpp
)
target_include_directories(stage241_3_integer_control_flow_conformance_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage241_3_integer_control_flow_conformance_tests PRIVATE winios_core)
winios_set_warnings(stage241_3_integer_control_flow_conformance_tests)
add_test(NAME stage241_3_integer_control_flow_conformance_tests COMMAND stage241_3_integer_control_flow_conformance_tests)

add_executable(stage241_5_macho_loader_hardening_tests
    tests/unit/stage241_5_macho_loader_hardening_tests.cpp
)
target_include_directories(stage241_5_macho_loader_hardening_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage241_5_macho_loader_hardening_tests PRIVATE winios_core)
winios_set_warnings(stage241_5_macho_loader_hardening_tests)
add_test(NAME stage241_5_macho_loader_hardening_tests COMMAND stage241_5_macho_loader_hardening_tests)

add_executable(stage241_8_runtime_wx_permission_tests
    tests/unit/stage241_8_runtime_wx_permission_tests.cpp
)
target_include_directories(stage241_8_runtime_wx_permission_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage241_8_runtime_wx_permission_tests PRIVATE winios_core)
winios_set_warnings(stage241_8_runtime_wx_permission_tests)
add_test(NAME stage241_8_runtime_wx_permission_tests COMMAND stage241_8_runtime_wx_permission_tests)

add_executable(stage241_10_multi_process_isolation_tests
    tests/unit/stage241_10_multi_process_isolation_tests.cpp
)
target_include_directories(stage241_10_multi_process_isolation_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage241_10_multi_process_isolation_tests PRIVATE winios_core)
winios_set_warnings(stage241_10_multi_process_isolation_tests)
add_test(NAME stage241_10_multi_process_isolation_tests COMMAND stage241_10_multi_process_isolation_tests)

add_executable(stage241_17_four_workload_e2e_tests
    tests/unit/stage241_17_four_workload_e2e_tests.cpp
)
target_include_directories(stage241_17_four_workload_e2e_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage241_17_four_workload_e2e_tests PRIVATE winios_core)
winios_set_warnings(stage241_17_four_workload_e2e_tests)
add_test(NAME stage241_17_four_workload_e2e_tests COMMAND stage241_17_four_workload_e2e_tests)

add_executable(stage241_20_deterministic_replay_tests
    tests/unit/stage241_20_deterministic_replay_tests.cpp
)
target_include_directories(stage241_20_deterministic_replay_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage241_20_deterministic_replay_tests PRIVATE winios_core)
winios_set_warnings(stage241_20_deterministic_replay_tests)
add_test(NAME stage241_20_deterministic_replay_tests COMMAND stage241_20_deterministic_replay_tests)

# -----------------------------------------------------------------------------
# Campaign 242 Tests: Guest Memory Coherence, Replay Verification & Reliability
# -----------------------------------------------------------------------------
add_executable(stage242_3_guest_memory_boundary_tests
    tests/unit/stage242_3_guest_memory_boundary_tests.cpp
)
target_include_directories(stage242_3_guest_memory_boundary_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage242_3_guest_memory_boundary_tests PRIVATE winios_core)
winios_set_warnings(stage242_3_guest_memory_boundary_tests)
add_test(NAME stage242_3_guest_memory_boundary_tests COMMAND stage242_3_guest_memory_boundary_tests)

add_executable(stage242_5_asid_lifecycle_tests
    tests/unit/stage242_5_asid_lifecycle_tests.cpp
)
target_include_directories(stage242_5_asid_lifecycle_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage242_5_asid_lifecycle_tests PRIVATE winios_core)
winios_set_warnings(stage242_5_asid_lifecycle_tests)
add_test(NAME stage242_5_asid_lifecycle_tests COMMAND stage242_5_asid_lifecycle_tests)

add_executable(stage242_7_cross_process_memory_isolation_tests
    tests/unit/stage242_7_cross_process_memory_isolation_tests.cpp
)
target_include_directories(stage242_7_cross_process_memory_isolation_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage242_7_cross_process_memory_isolation_tests PRIVATE winios_core)
winios_set_warnings(stage242_7_cross_process_memory_isolation_tests)
add_test(NAME stage242_7_cross_process_memory_isolation_tests COMMAND stage242_7_cross_process_memory_isolation_tests)

add_executable(stage242_11_guest_memory_replay_tests
    tests/unit/stage242_11_guest_memory_replay_tests.cpp
)
target_include_directories(stage242_11_guest_memory_replay_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage242_11_guest_memory_replay_tests PRIVATE winios_core)
winios_set_warnings(stage242_11_guest_memory_replay_tests)
add_test(NAME stage242_11_guest_memory_replay_tests COMMAND stage242_11_guest_memory_replay_tests)

add_executable(stage242_14_replay_corruption_handling_tests
    tests/unit/stage242_14_replay_corruption_handling_tests.cpp
)
target_include_directories(stage242_14_replay_corruption_handling_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage242_14_replay_corruption_handling_tests PRIVATE winios_core)
winios_set_warnings(stage242_14_replay_corruption_handling_tests)
add_test(NAME stage242_14_replay_corruption_handling_tests COMMAND stage242_14_replay_corruption_handling_tests)

add_executable(stage242_15_aapcs64_abi_verification_tests
    tests/unit/stage242_15_aapcs64_abi_verification_tests.cpp
)
target_include_directories(stage242_15_aapcs64_abi_verification_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage242_15_aapcs64_abi_verification_tests PRIVATE winios_core)
winios_set_warnings(stage242_15_aapcs64_abi_verification_tests)
add_test(NAME stage242_15_aapcs64_abi_verification_tests COMMAND stage242_15_aapcs64_abi_verification_tests)

add_executable(stage242_16_fp_simd_contract_tests
    tests/unit/stage242_16_fp_simd_contract_tests.cpp
)
target_include_directories(stage242_16_fp_simd_contract_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage242_16_fp_simd_contract_tests PRIVATE winios_core)
winios_set_warnings(stage242_16_fp_simd_contract_tests)
add_test(NAME stage242_16_fp_simd_contract_tests COMMAND stage242_16_fp_simd_contract_tests)

add_executable(stage242_18_syscall_pointer_boundary_tests
    tests/unit/stage242_18_syscall_pointer_boundary_tests.cpp
)
target_include_directories(stage242_18_syscall_pointer_boundary_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage242_18_syscall_pointer_boundary_tests PRIVATE winios_core)
winios_set_warnings(stage242_18_syscall_pointer_boundary_tests)
add_test(NAME stage242_18_syscall_pointer_boundary_tests COMMAND stage242_18_syscall_pointer_boundary_tests)

add_executable(stage242_20_four_workload_stress_tests
    tests/unit/stage242_20_four_workload_stress_tests.cpp
)
target_include_directories(stage242_20_four_workload_stress_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage242_20_four_workload_stress_tests PRIVATE winios_core)
winios_set_warnings(stage242_20_four_workload_stress_tests)
add_test(NAME stage242_20_four_workload_stress_tests COMMAND stage242_20_four_workload_stress_tests)

# -----------------------------------------------------------------------------
# Campaign 243 Tests: Deterministic Replay V2, Translation Coherence & ABI
# -----------------------------------------------------------------------------
add_executable(stage243_2_replay_v2_serialization_tests
    tests/unit/stage243_2_replay_v2_serialization_tests.cpp
)
target_include_directories(stage243_2_replay_v2_serialization_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage243_2_replay_v2_serialization_tests PRIVATE winios_core)
winios_set_warnings(stage243_2_replay_v2_serialization_tests)
add_test(NAME stage243_2_replay_v2_serialization_tests COMMAND stage243_2_replay_v2_serialization_tests)

add_executable(stage243_10_asid_generation_invalidation_tests
    tests/unit/stage243_10_asid_generation_invalidation_tests.cpp
)
target_include_directories(stage243_10_asid_generation_invalidation_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage243_10_asid_generation_invalidation_tests PRIVATE winios_core)
winios_set_warnings(stage243_10_asid_generation_invalidation_tests)
add_test(NAME stage243_10_asid_generation_invalidation_tests COMMAND stage243_10_asid_generation_invalidation_tests)

add_executable(stage243_13_multi_process_isolation_stress_tests
    tests/unit/stage243_13_multi_process_isolation_stress_tests.cpp
)
target_include_directories(stage243_13_multi_process_isolation_stress_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage243_13_multi_process_isolation_stress_tests PRIVATE winios_core)
winios_set_warnings(stage243_13_multi_process_isolation_stress_tests)
add_test(NAME stage243_13_multi_process_isolation_stress_tests COMMAND stage243_13_multi_process_isolation_stress_tests)

add_executable(stage243_14_aapcs64_lr_preservation_tests
    tests/unit/stage243_14_aapcs64_lr_preservation_tests.cpp
)
target_include_directories(stage243_14_aapcs64_lr_preservation_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage243_14_aapcs64_lr_preservation_tests PRIVATE winios_core)
winios_set_warnings(stage243_14_aapcs64_lr_preservation_tests)
add_test(NAME stage243_14_aapcs64_lr_preservation_tests COMMAND stage243_14_aapcs64_lr_preservation_tests)

add_executable(stage243_15_fp_simd_matrix_tests
    tests/unit/stage243_15_fp_simd_matrix_tests.cpp
)
target_include_directories(stage243_15_fp_simd_matrix_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage243_15_fp_simd_matrix_tests PRIVATE winios_core)
winios_set_warnings(stage243_15_fp_simd_matrix_tests)
add_test(NAME stage243_15_fp_simd_matrix_tests COMMAND stage243_15_fp_simd_matrix_tests)

add_executable(stage243_17_darwin_syscall_nzcv_conformance_tests
    tests/unit/stage243_17_darwin_syscall_nzcv_conformance_tests.cpp
)
target_include_directories(stage243_17_darwin_syscall_nzcv_conformance_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage243_17_darwin_syscall_nzcv_conformance_tests PRIVATE winios_core)
winios_set_warnings(stage243_17_darwin_syscall_nzcv_conformance_tests)
add_test(NAME stage243_17_darwin_syscall_nzcv_conformance_tests COMMAND stage243_17_darwin_syscall_nzcv_conformance_tests)

add_executable(stage243_20_four_workload_replay_lifecycle_tests
    tests/unit/stage243_20_four_workload_replay_lifecycle_tests.cpp
)
target_include_directories(stage243_20_four_workload_replay_lifecycle_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage243_20_four_workload_replay_lifecycle_tests PRIVATE winios_core)
winios_set_warnings(stage243_20_four_workload_replay_lifecycle_tests)
add_test(NAME stage243_20_four_workload_replay_lifecycle_tests COMMAND stage243_20_four_workload_replay_lifecycle_tests)

# Campaign 244 Test Targets
add_executable(stage244_4_sha256_vector_validation_tests
    tests/unit/stage244_4_sha256_vector_validation_tests.cpp
)
target_include_directories(stage244_4_sha256_vector_validation_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage244_4_sha256_vector_validation_tests PRIVATE winios_core)
winios_set_warnings(stage244_4_sha256_vector_validation_tests)
add_test(NAME stage244_4_sha256_vector_validation_tests COMMAND stage244_4_sha256_vector_validation_tests)

add_executable(stage244_6_adversarial_replay_deserialization_tests
    tests/unit/stage244_6_adversarial_replay_deserialization_tests.cpp
)
target_include_directories(stage244_6_adversarial_replay_deserialization_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage244_6_adversarial_replay_deserialization_tests PRIVATE winios_core)
winios_set_warnings(stage244_6_adversarial_replay_deserialization_tests)
add_test(NAME stage244_6_adversarial_replay_deserialization_tests COMMAND stage244_6_adversarial_replay_deserialization_tests)

add_executable(stage244_10_asid_fail_closed_exhaustion_tests
    tests/unit/stage244_10_asid_fail_closed_exhaustion_tests.cpp
)
target_include_directories(stage244_10_asid_fail_closed_exhaustion_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage244_10_asid_fail_closed_exhaustion_tests PRIVATE winios_core)
winios_set_warnings(stage244_10_asid_fail_closed_exhaustion_tests)
add_test(NAME stage244_10_asid_fail_closed_exhaustion_tests COMMAND stage244_10_asid_fail_closed_exhaustion_tests)

add_executable(stage244_14_darwin_nzcv_representation_tests
    tests/unit/stage244_14_darwin_nzcv_representation_tests.cpp
)
target_include_directories(stage244_14_darwin_nzcv_representation_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage244_14_darwin_nzcv_representation_tests PRIVATE winios_core)
winios_set_warnings(stage244_14_darwin_nzcv_representation_tests)
add_test(NAME stage244_14_darwin_nzcv_representation_tests COMMAND stage244_14_darwin_nzcv_representation_tests)

add_executable(stage244_15_aapcs64_nested_call_tests
    tests/unit/stage244_15_aapcs64_nested_call_tests.cpp
)
target_include_directories(stage244_15_aapcs64_nested_call_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage244_15_aapcs64_nested_call_tests PRIVATE winios_core)
winios_set_warnings(stage244_15_aapcs64_nested_call_tests)
add_test(NAME stage244_15_aapcs64_nested_call_tests COMMAND stage244_15_aapcs64_nested_call_tests)

add_executable(stage244_20_four_workload_failure_injection_tests
    tests/unit/stage244_20_four_workload_failure_injection_tests.cpp
)
target_include_directories(stage244_20_four_workload_failure_injection_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage244_20_four_workload_failure_injection_tests PRIVATE winios_core)
winios_set_warnings(stage244_20_four_workload_failure_injection_tests)
add_test(NAME stage244_20_four_workload_failure_injection_tests COMMAND stage244_20_four_workload_failure_injection_tests)

# Campaign 246 Test Targets
add_executable(stage246_2_integer_data_processing_tests
    tests/unit/stage246_2_integer_data_processing_tests.cpp
)
target_include_directories(stage246_2_integer_data_processing_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage246_2_integer_data_processing_tests PRIVATE winios_core)
winios_set_warnings(stage246_2_integer_data_processing_tests)
add_test(NAME stage246_2_integer_data_processing_tests COMMAND stage246_2_integer_data_processing_tests)

add_executable(stage246_3_bitfield_shift_movement_tests
    tests/unit/stage246_3_bitfield_shift_movement_tests.cpp
)
target_include_directories(stage246_3_bitfield_shift_movement_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage246_3_bitfield_shift_movement_tests PRIVATE winios_core)
winios_set_warnings(stage246_3_bitfield_shift_movement_tests)
add_test(NAME stage246_3_bitfield_shift_movement_tests COMMAND stage246_3_bitfield_shift_movement_tests)

add_executable(stage246_6_advanced_integer_divide_multiply_tests
    tests/unit/stage246_6_advanced_integer_divide_multiply_tests.cpp
)
target_include_directories(stage246_6_advanced_integer_divide_multiply_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage246_6_advanced_integer_divide_multiply_tests PRIVATE winios_core)
winios_set_warnings(stage246_6_advanced_integer_divide_multiply_tests)
add_test(NAME stage246_6_advanced_integer_divide_multiply_tests COMMAND stage246_6_advanced_integer_divide_multiply_tests)

add_executable(stage246_14_virtual_timer_counter_tests
    tests/unit/stage246_14_virtual_timer_counter_tests.cpp
)
target_include_directories(stage246_14_virtual_timer_counter_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage246_14_virtual_timer_counter_tests PRIVATE winios_core)
winios_set_warnings(stage246_14_virtual_timer_counter_tests)
add_test(NAME stage246_14_virtual_timer_counter_tests COMMAND stage246_14_virtual_timer_counter_tests)

add_executable(stage246_15_interrupt_delivery_tests
    tests/unit/stage246_15_interrupt_delivery_tests.cpp
)
target_include_directories(stage246_15_interrupt_delivery_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage246_15_interrupt_delivery_tests PRIVATE winios_core)
winios_set_warnings(stage246_15_interrupt_delivery_tests)
add_test(NAME stage246_15_interrupt_delivery_tests COMMAND stage246_15_interrupt_delivery_tests)

add_executable(stage246_20_four_workload_execution_certification_tests
    tests/unit/stage246_20_four_workload_execution_certification_tests.cpp
)
target_include_directories(stage246_20_four_workload_execution_certification_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage246_20_four_workload_execution_certification_tests PRIVATE winios_core)
winios_set_warnings(stage246_20_four_workload_execution_certification_tests)
add_test(NAME stage246_20_four_workload_execution_certification_tests COMMAND stage246_20_four_workload_execution_certification_tests)

# Campaign 247 Test Targets
add_executable(stage247_3_guest_timer_interrupt_workload_tests
    tests/unit/stage247_3_guest_timer_interrupt_workload_tests.cpp
)
target_include_directories(stage247_3_guest_timer_interrupt_workload_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage247_3_guest_timer_interrupt_workload_tests PRIVATE winios_core)
winios_set_warnings(stage247_3_guest_timer_interrupt_workload_tests)
add_test(NAME stage247_3_guest_timer_interrupt_workload_tests COMMAND stage247_3_guest_timer_interrupt_workload_tests)

add_executable(stage247_6_exclusive_monitor_memory_ordering_tests
    tests/unit/stage247_6_exclusive_monitor_memory_ordering_tests.cpp
)
target_include_directories(stage247_6_exclusive_monitor_memory_ordering_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage247_6_exclusive_monitor_memory_ordering_tests PRIVATE winios_core)
winios_set_warnings(stage247_6_exclusive_monitor_memory_ordering_tests)
add_test(NAME stage247_6_exclusive_monitor_memory_ordering_tests COMMAND stage247_6_exclusive_monitor_memory_ordering_tests)

add_executable(stage247_8_dma_ownership_coherency_tests
    tests/unit/stage247_8_dma_ownership_coherency_tests.cpp
)
target_include_directories(stage247_8_dma_ownership_coherency_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage247_8_dma_ownership_coherency_tests PRIVATE winios_core)
winios_set_warnings(stage247_8_dma_ownership_coherency_tests)
add_test(NAME stage247_8_dma_ownership_coherency_tests COMMAND stage247_8_dma_ownership_coherency_tests)

add_executable(stage247_11_uart_guest_io_interrupt_tests
    tests/unit/stage247_11_uart_guest_io_interrupt_tests.cpp
)
target_include_directories(stage247_11_uart_guest_io_interrupt_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage247_11_uart_guest_io_interrupt_tests PRIVATE winios_core)
winios_set_warnings(stage247_11_uart_guest_io_interrupt_tests)
add_test(NAME stage247_11_uart_guest_io_interrupt_tests COMMAND stage247_11_uart_guest_io_interrupt_tests)

add_executable(stage247_18_multiprocess_isolation_fault_containment_tests
    tests/unit/stage247_18_multiprocess_isolation_fault_containment_tests.cpp
)
target_include_directories(stage247_18_multiprocess_isolation_fault_containment_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage247_18_multiprocess_isolation_fault_containment_tests PRIVATE winios_core)
winios_set_warnings(stage247_18_multiprocess_isolation_fault_containment_tests)
add_test(NAME stage247_18_multiprocess_isolation_fault_containment_tests COMMAND stage247_18_multiprocess_isolation_fault_containment_tests)

add_executable(stage247_20_integrated_workload_certification_tests
    tests/unit/stage247_20_integrated_workload_certification_tests.cpp
)
target_include_directories(stage247_20_integrated_workload_certification_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage247_20_integrated_workload_certification_tests PRIVATE winios_core)
winios_set_warnings(stage247_20_integrated_workload_certification_tests)
add_test(NAME stage247_20_integrated_workload_certification_tests COMMAND stage247_20_integrated_workload_certification_tests)

# Campaign 248 Test Targets
add_executable(stage248_3_guest_driven_dma_workload_tests
    tests/unit/stage248_3_guest_driven_dma_workload_tests.cpp
)
target_include_directories(stage248_3_guest_driven_dma_workload_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage248_3_guest_driven_dma_workload_tests PRIVATE winios_core)
winios_set_warnings(stage248_3_guest_driven_dma_workload_tests)
add_test(NAME stage248_3_guest_driven_dma_workload_tests COMMAND stage248_3_guest_driven_dma_workload_tests)

add_executable(stage248_7_guest_uart_echo_workload_tests
    tests/unit/stage248_7_guest_uart_echo_workload_tests.cpp
)
target_include_directories(stage248_7_guest_uart_echo_workload_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage248_7_guest_uart_echo_workload_tests PRIVATE winios_core)
winios_set_warnings(stage248_7_guest_uart_echo_workload_tests)
add_test(NAME stage248_7_guest_uart_echo_workload_tests COMMAND stage248_7_guest_uart_echo_workload_tests)

add_executable(stage248_9_gicv3_eoi_deactivation_tests
    tests/unit/stage248_9_gicv3_eoi_deactivation_tests.cpp
)
target_include_directories(stage248_9_gicv3_eoi_deactivation_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage248_9_gicv3_eoi_deactivation_tests PRIVATE winios_core)
winios_set_warnings(stage248_9_gicv3_eoi_deactivation_tests)
add_test(NAME stage248_9_gicv3_eoi_deactivation_tests COMMAND stage248_9_gicv3_eoi_deactivation_tests)

add_executable(stage248_11_smp_exclusive_contention_tests
    tests/unit/stage248_11_smp_exclusive_contention_tests.cpp
)
target_include_directories(stage248_11_smp_exclusive_contention_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage248_11_smp_exclusive_contention_tests PRIVATE winios_core)
winios_set_warnings(stage248_11_smp_exclusive_contention_tests)
add_test(NAME stage248_11_smp_exclusive_contention_tests COMMAND stage248_11_smp_exclusive_contention_tests)

add_executable(stage248_13_guest_fp_simd_workload_tests
    tests/unit/stage248_13_guest_fp_simd_workload_tests.cpp
)
target_include_directories(stage248_13_guest_fp_simd_workload_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage248_13_guest_fp_simd_workload_tests PRIVATE winios_core)
winios_set_warnings(stage248_13_guest_fp_simd_workload_tests)
add_test(NAME stage248_13_guest_fp_simd_workload_tests COMMAND stage248_13_guest_fp_simd_workload_tests)

add_executable(stage248_17_replay_perturbation_divergence_tests
    tests/unit/stage248_17_replay_perturbation_divergence_tests.cpp
)
target_include_directories(stage248_17_replay_perturbation_divergence_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage248_17_replay_perturbation_divergence_tests PRIVATE winios_core)
winios_set_warnings(stage248_17_replay_perturbation_divergence_tests)
add_test(NAME stage248_17_replay_perturbation_divergence_tests COMMAND stage248_17_replay_perturbation_divergence_tests)

# Campaign 249 Test Targets
add_executable(stage249_4_guest_dma_interrupt_workload_tests
    tests/unit/stage249_4_guest_dma_interrupt_workload_tests.cpp
)
target_include_directories(stage249_4_guest_dma_interrupt_workload_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage249_4_guest_dma_interrupt_workload_tests PRIVATE winios_core)
winios_set_warnings(stage249_4_guest_dma_interrupt_workload_tests)
add_test(NAME stage249_4_guest_dma_interrupt_workload_tests COMMAND stage249_4_guest_dma_interrupt_workload_tests)

add_executable(stage249_7_guest_uart_rx_interrupt_workload_tests
    tests/unit/stage249_7_guest_uart_rx_interrupt_workload_tests.cpp
)
target_include_directories(stage249_7_guest_uart_rx_interrupt_workload_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage249_7_guest_uart_rx_interrupt_workload_tests PRIVATE winios_core)
winios_set_warnings(stage249_7_guest_uart_rx_interrupt_workload_tests)
add_test(NAME stage249_7_guest_uart_rx_interrupt_workload_tests COMMAND stage249_7_guest_uart_rx_interrupt_workload_tests)

add_executable(stage249_10_concurrent_device_interrupt_tests
    tests/unit/stage249_10_concurrent_device_interrupt_tests.cpp
)
target_include_directories(stage249_10_concurrent_device_interrupt_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage249_10_concurrent_device_interrupt_tests PRIVATE winios_core)
winios_set_warnings(stage249_10_concurrent_device_interrupt_tests)
add_test(NAME stage249_10_concurrent_device_interrupt_tests COMMAND stage249_10_concurrent_device_interrupt_tests)

add_executable(stage249_12_smp_producer_consumer_barrier_tests
    tests/unit/stage249_12_smp_producer_consumer_barrier_tests.cpp
)
target_include_directories(stage249_12_smp_producer_consumer_barrier_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage249_12_smp_producer_consumer_barrier_tests PRIVATE winios_core)
winios_set_warnings(stage249_12_smp_producer_consumer_barrier_tests)
add_test(NAME stage249_12_smp_producer_consumer_barrier_tests COMMAND stage249_12_smp_producer_consumer_barrier_tests)

add_executable(stage249_17_peripheral_event_replay_tests
    tests/unit/stage249_17_peripheral_event_replay_tests.cpp
)
target_include_directories(stage249_17_peripheral_event_replay_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage249_17_peripheral_event_replay_tests PRIVATE winios_core)
winios_set_warnings(stage249_17_peripheral_event_replay_tests)
add_test(NAME stage249_17_peripheral_event_replay_tests COMMAND stage249_17_peripheral_event_replay_tests)

add_executable(stage249_21_unified_peripheral_workload_certification_tests
    tests/unit/stage249_21_unified_peripheral_workload_certification_tests.cpp
)
target_include_directories(stage249_21_unified_peripheral_workload_certification_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage249_21_unified_peripheral_workload_certification_tests PRIVATE winios_core)
winios_set_warnings(stage249_21_unified_peripheral_workload_certification_tests)
add_test(NAME stage249_21_unified_peripheral_workload_certification_tests COMMAND stage249_21_unified_peripheral_workload_certification_tests)

# Campaign 250 Test Targets
add_executable(stage250_4_kernel_loader_and_memory_map_tests
    tests/unit/stage250_4_kernel_loader_and_memory_map_tests.cpp
)
target_include_directories(stage250_4_kernel_loader_and_memory_map_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage250_4_kernel_loader_and_memory_map_tests PRIVATE winios_core)
winios_set_warnings(stage250_4_kernel_loader_and_memory_map_tests)
add_test(NAME stage250_4_kernel_loader_and_memory_map_tests COMMAND stage250_4_kernel_loader_and_memory_map_tests)

add_executable(stage250_8_kernel_boot_mmu_and_exception_tests
    tests/unit/stage250_8_kernel_boot_mmu_and_exception_tests.cpp
)
target_include_directories(stage250_8_kernel_boot_mmu_and_exception_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage250_8_kernel_boot_mmu_and_exception_tests PRIVATE winios_core)
winios_set_warnings(stage250_8_kernel_boot_mmu_and_exception_tests)
add_test(NAME stage250_8_kernel_boot_mmu_and_exception_tests COMMAND stage250_8_kernel_boot_mmu_and_exception_tests)

add_executable(stage250_11_timer_console_and_boot_args_tests
    tests/unit/stage250_11_timer_console_and_boot_args_tests.cpp
)
target_include_directories(stage250_11_timer_console_and_boot_args_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage250_11_timer_console_and_boot_args_tests PRIVATE winios_core)
winios_set_warnings(stage250_11_timer_console_and_boot_args_tests)
add_test(NAME stage250_11_timer_console_and_boot_args_tests COMMAND stage250_11_timer_console_and_boot_args_tests)

add_executable(stage250_15_xnu_memory_smp_and_cpu_features_tests
    tests/unit/stage250_15_xnu_memory_smp_and_cpu_features_tests.cpp
)
target_include_directories(stage250_15_xnu_memory_smp_and_cpu_features_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage250_15_xnu_memory_smp_and_cpu_features_tests PRIVATE winios_core)
winios_set_warnings(stage250_15_xnu_memory_smp_and_cpu_features_tests)
add_test(NAME stage250_15_xnu_memory_smp_and_cpu_features_tests COMMAND stage250_15_xnu_memory_smp_and_cpu_features_tests)

add_executable(stage250_18_genuine_xnu_entry_and_milestones_tests
    tests/unit/stage250_18_genuine_xnu_entry_and_milestones_tests.cpp
)
target_include_directories(stage250_18_genuine_xnu_entry_and_milestones_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage250_18_genuine_xnu_entry_and_milestones_tests PRIVATE winios_core)
winios_set_warnings(stage250_18_genuine_xnu_entry_and_milestones_tests)
add_test(NAME stage250_18_genuine_xnu_entry_and_milestones_tests COMMAND stage250_18_genuine_xnu_entry_and_milestones_tests)

add_executable(stage250_21_kernel_replay_and_runtime_certification_tests
    tests/unit/stage250_21_kernel_replay_and_runtime_certification_tests.cpp
)
target_include_directories(stage250_21_kernel_replay_and_runtime_certification_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage250_21_kernel_replay_and_runtime_certification_tests PRIVATE winios_core)
winios_set_warnings(stage250_21_kernel_replay_and_runtime_certification_tests)
add_test(NAME stage250_21_kernel_replay_and_runtime_certification_tests COMMAND stage250_21_kernel_replay_and_runtime_certification_tests)

# Campaign 251 Test Targets
add_executable(stage251_4_memory_overlap_and_wx_tests
    tests/unit/stage251_4_memory_overlap_and_wx_tests.cpp
)
target_include_directories(stage251_4_memory_overlap_and_wx_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage251_4_memory_overlap_and_wx_tests PRIVATE winios_core)
winios_set_warnings(stage251_4_memory_overlap_and_wx_tests)
add_test(NAME stage251_4_memory_overlap_and_wx_tests COMMAND stage251_4_memory_overlap_and_wx_tests)

add_executable(stage251_8_mmu_descriptors_and_aic2_tests
    tests/unit/stage251_8_mmu_descriptors_and_aic2_tests.cpp
)
target_include_directories(stage251_8_mmu_descriptors_and_aic2_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage251_8_mmu_descriptors_and_aic2_tests PRIVATE winios_core)
winios_set_warnings(stage251_8_mmu_descriptors_and_aic2_tests)
add_test(NAME stage251_8_mmu_descriptors_and_aic2_tests COMMAND stage251_8_mmu_descriptors_and_aic2_tests)

add_executable(stage251_12_source_provenance_and_entry_tests
    tests/unit/stage251_12_source_provenance_and_entry_tests.cpp
)
target_include_directories(stage251_12_source_provenance_and_entry_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage251_12_source_provenance_and_entry_tests PRIVATE winios_core)
winios_set_warnings(stage251_12_source_provenance_and_entry_tests)
add_test(NAME stage251_12_source_provenance_and_entry_tests COMMAND stage251_12_source_provenance_and_entry_tests)

add_executable(stage251_16_kernel_allocator_and_task_lifecycle_tests
    tests/unit/stage251_16_kernel_allocator_and_task_lifecycle_tests.cpp
)
target_include_directories(stage251_16_kernel_allocator_and_task_lifecycle_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage251_16_kernel_allocator_and_task_lifecycle_tests PRIVATE winios_core)
winios_set_warnings(stage251_16_kernel_allocator_and_task_lifecycle_tests)
add_test(NAME stage251_16_kernel_allocator_and_task_lifecycle_tests COMMAND stage251_16_kernel_allocator_and_task_lifecycle_tests)

add_executable(stage251_20_scheduler_sync_and_ipc_tests
    tests/unit/stage251_20_scheduler_sync_and_ipc_tests.cpp
)
target_include_directories(stage251_20_scheduler_sync_and_ipc_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage251_20_scheduler_sync_and_ipc_tests PRIVATE winios_core)
winios_set_warnings(stage251_20_scheduler_sync_and_ipc_tests)
add_test(NAME stage251_20_scheduler_sync_and_ipc_tests COMMAND stage251_20_scheduler_sync_and_ipc_tests)

add_executable(stage251_22_boot_replay_and_security_audit_tests
    tests/unit/stage251_22_boot_replay_and_security_audit_tests.cpp
)
target_include_directories(stage251_22_boot_replay_and_security_audit_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage251_22_boot_replay_and_security_audit_tests PRIVATE winios_core)
winios_set_warnings(stage251_22_boot_replay_and_security_audit_tests)
add_test(NAME stage251_22_boot_replay_and_security_audit_tests COMMAND stage251_22_boot_replay_and_security_audit_tests)

# Campaign 252: Physical Memory Correctness, Architectural Fault Delivery, XNU Execution Provenance & Interrupt-Driven Kernel Continuation
add_executable(stage252_4_canonical_map_and_frame_ownership_tests
    tests/unit/stage252_4_canonical_map_and_frame_ownership_tests.cpp
)
target_include_directories(stage252_4_canonical_map_and_frame_ownership_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage252_4_canonical_map_and_frame_ownership_tests PRIVATE winios_core)
winios_set_warnings(stage252_4_canonical_map_and_frame_ownership_tests)
add_test(NAME stage252_4_canonical_map_and_frame_ownership_tests COMMAND stage252_4_canonical_map_and_frame_ownership_tests)

add_executable(stage252_8_mmu_decoder_faults_and_wx_tests
    tests/unit/stage252_8_mmu_decoder_faults_and_wx_tests.cpp
)
target_include_directories(stage252_8_mmu_decoder_faults_and_wx_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage252_8_mmu_decoder_faults_and_wx_tests PRIVATE winios_core)
winios_set_warnings(stage252_8_mmu_decoder_faults_and_wx_tests)
add_test(NAME stage252_8_mmu_decoder_faults_and_wx_tests COMMAND stage252_8_mmu_decoder_faults_and_wx_tests)

add_executable(stage252_13_macho_entry_provenance_and_register_tests
    tests/unit/stage252_13_macho_entry_provenance_and_register_tests.cpp
)
target_include_directories(stage252_13_macho_entry_provenance_and_register_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage252_13_macho_entry_provenance_and_register_tests PRIVATE winios_core)
winios_set_warnings(stage252_13_macho_entry_provenance_and_register_tests)
add_test(NAME stage252_13_macho_entry_provenance_and_register_tests COMMAND stage252_13_macho_entry_provenance_and_register_tests)

add_executable(stage252_17_memory_bootstrap_smp_and_sched_tests
    tests/unit/stage252_17_memory_bootstrap_smp_and_sched_tests.cpp
)
target_include_directories(stage252_17_memory_bootstrap_smp_and_sched_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage252_17_memory_bootstrap_smp_and_sched_tests PRIVATE winios_core)
winios_set_warnings(stage252_17_memory_bootstrap_smp_and_sched_tests)
add_test(NAME stage252_17_memory_bootstrap_smp_and_sched_tests COMMAND stage252_17_memory_bootstrap_smp_and_sched_tests)

add_executable(stage252_21_interrupt_wfi_continuation_and_ipc_tests
    tests/unit/stage252_21_interrupt_wfi_continuation_and_ipc_tests.cpp
)
target_include_directories(stage252_21_interrupt_wfi_continuation_and_ipc_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage252_21_interrupt_wfi_continuation_and_ipc_tests PRIVATE winios_core)
winios_set_warnings(stage252_21_interrupt_wfi_continuation_and_ipc_tests)
add_test(NAME stage252_21_interrupt_wfi_continuation_and_ipc_tests COMMAND stage252_21_interrupt_wfi_continuation_and_ipc_tests)

add_executable(stage252_23_replay_fault_injection_and_security_tests
    tests/unit/stage252_23_replay_fault_injection_and_security_tests.cpp
)
target_include_directories(stage252_23_replay_fault_injection_and_security_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage252_23_replay_fault_injection_and_security_tests PRIVATE winios_core)
winios_set_warnings(stage252_23_replay_fault_injection_and_security_tests)
add_test(NAME stage252_23_replay_fault_injection_and_security_tests COMMAND stage252_23_replay_fault_injection_and_security_tests)

# Campaign 253: XNU Interrupt Integration, Runtime Provenance, Scheduler Handoff & Kernel Continuation
add_executable(stage253_4_memory_translation_and_wx_lifecycle_tests
    tests/unit/stage253_4_memory_translation_and_wx_lifecycle_tests.cpp
)
target_include_directories(stage253_4_memory_translation_and_wx_lifecycle_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage253_4_memory_translation_and_wx_lifecycle_tests PRIVATE winios_core)
winios_set_warnings(stage253_4_memory_translation_and_wx_lifecycle_tests)
add_test(NAME stage253_4_memory_translation_and_wx_lifecycle_tests COMMAND stage253_4_memory_translation_and_wx_lifecycle_tests)

add_executable(stage253_8_aic2_exception_entry_and_vectors_tests
    tests/unit/stage253_8_aic2_exception_entry_and_vectors_tests.cpp
)
target_include_directories(stage253_8_aic2_exception_entry_and_vectors_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage253_8_aic2_exception_entry_and_vectors_tests PRIVATE winios_core)
winios_set_warnings(stage253_8_aic2_exception_entry_and_vectors_tests)
add_test(NAME stage253_8_aic2_exception_entry_and_vectors_tests COMMAND stage253_8_aic2_exception_entry_and_vectors_tests)

add_executable(stage253_13_xnu_provenance_and_continuation_tests
    tests/unit/stage253_13_xnu_provenance_and_continuation_tests.cpp
)
target_include_directories(stage253_13_xnu_provenance_and_continuation_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage253_13_xnu_provenance_and_continuation_tests PRIVATE winios_core)
winios_set_warnings(stage253_13_xnu_provenance_and_continuation_tests)
add_test(NAME stage253_13_xnu_provenance_and_continuation_tests COMMAND stage253_13_xnu_provenance_and_continuation_tests)

add_executable(stage253_17_timer_scheduler_and_smp_isolation_tests
    tests/unit/stage253_17_timer_scheduler_and_smp_isolation_tests.cpp
)
target_include_directories(stage253_17_timer_scheduler_and_smp_isolation_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage253_17_timer_scheduler_and_smp_isolation_tests PRIVATE winios_core)
winios_set_warnings(stage253_17_timer_scheduler_and_smp_isolation_tests)
add_test(NAME stage253_17_timer_scheduler_and_smp_isolation_tests COMMAND stage253_17_timer_scheduler_and_smp_isolation_tests)

add_executable(stage253_21_device_ipc_and_level4_review_tests
    tests/unit/stage253_21_device_ipc_and_level4_review_tests.cpp
)
target_include_directories(stage253_21_device_ipc_and_level4_review_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage253_21_device_ipc_and_level4_review_tests PRIVATE winios_core)
winios_set_warnings(stage253_21_device_ipc_and_level4_review_tests)
add_test(NAME stage253_21_device_ipc_and_level4_review_tests COMMAND stage253_21_device_ipc_and_level4_review_tests)

add_executable(stage253_23_replay_fault_injection_and_security_tests
    tests/unit/stage253_23_replay_fault_injection_and_security_tests.cpp
)
target_include_directories(stage253_23_replay_fault_injection_and_security_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage253_23_replay_fault_injection_and_security_tests PRIVATE winios_core)
winios_set_warnings(stage253_23_replay_fault_injection_and_security_tests)
add_test(NAME stage253_23_replay_fault_injection_and_security_tests COMMAND stage253_23_replay_fault_injection_and_security_tests)

# Campaign 254: Unified Physical Memory Ownership, Genuine XNU Exception Provenance & Upstream Runtime Entry
add_executable(stage254_4_unified_memory_ownership_and_stack_lifetime_tests
    tests/unit/stage254_4_unified_memory_ownership_and_stack_lifetime_tests.cpp
)
target_include_directories(stage254_4_unified_memory_ownership_and_stack_lifetime_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage254_4_unified_memory_ownership_and_stack_lifetime_tests PRIVATE winios_core)
winios_set_warnings(stage254_4_unified_memory_ownership_and_stack_lifetime_tests)
add_test(NAME stage254_4_unified_memory_ownership_and_stack_lifetime_tests COMMAND stage254_4_unified_memory_ownership_and_stack_lifetime_tests)

add_executable(stage254_8_mmu_wx_reclamation_and_aic2_regression_tests
    tests/unit/stage254_8_mmu_wx_reclamation_and_aic2_regression_tests.cpp
)
target_include_directories(stage254_8_mmu_wx_reclamation_and_aic2_regression_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage254_8_mmu_wx_reclamation_and_aic2_regression_tests PRIVATE winios_core)
winios_set_warnings(stage254_8_mmu_wx_reclamation_and_aic2_regression_tests)
add_test(NAME stage254_8_mmu_wx_reclamation_and_aic2_regression_tests COMMAND stage254_8_mmu_wx_reclamation_and_aic2_regression_tests)

add_executable(stage254_12_macho_provenance_and_handler_80280_audit_tests
    tests/unit/stage254_12_macho_provenance_and_handler_80280_audit_tests.cpp
)
target_include_directories(stage254_12_macho_provenance_and_handler_80280_audit_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage254_12_macho_provenance_and_handler_80280_audit_tests PRIVATE winios_core)
winios_set_warnings(stage254_12_macho_provenance_and_handler_80280_audit_tests)
add_test(NAME stage254_12_macho_provenance_and_handler_80280_audit_tests COMMAND stage254_12_macho_provenance_and_handler_80280_audit_tests)

add_executable(stage254_16_xnu_vector_feasibility_and_pmap_readiness_tests
    tests/unit/stage254_16_xnu_vector_feasibility_and_pmap_readiness_tests.cpp
)
target_include_directories(stage254_16_xnu_vector_feasibility_and_pmap_readiness_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage254_16_xnu_vector_feasibility_and_pmap_readiness_tests PRIVATE winios_core)
winios_set_warnings(stage254_16_xnu_vector_feasibility_and_pmap_readiness_tests)
add_test(NAME stage254_16_xnu_vector_feasibility_and_pmap_readiness_tests COMMAND stage254_16_xnu_vector_feasibility_and_pmap_readiness_tests)

add_executable(stage254_21_scheduler_provenance_replay_and_runtime_entry_tests
    tests/unit/stage254_21_scheduler_provenance_replay_and_runtime_entry_tests.cpp
)
target_include_directories(stage254_21_scheduler_provenance_replay_and_runtime_entry_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage254_21_scheduler_provenance_replay_and_runtime_entry_tests PRIVATE winios_core)
winios_set_warnings(stage254_21_scheduler_provenance_replay_and_runtime_entry_tests)
add_test(NAME stage254_21_scheduler_provenance_replay_and_runtime_entry_tests COMMAND stage254_21_scheduler_provenance_replay_and_runtime_entry_tests)

add_executable(stage254_23_security_audit_and_level4_gate_tests
    tests/unit/stage254_23_security_audit_and_level4_gate_tests.cpp
)
target_include_directories(stage254_23_security_audit_and_level4_gate_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage254_23_security_audit_and_level4_gate_tests PRIVATE winios_core)
winios_set_warnings(stage254_23_security_audit_and_level4_gate_tests)
add_test(NAME stage254_23_security_audit_and_level4_gate_tests COMMAND stage254_23_security_audit_and_level4_gate_tests)

add_executable(stage255_5_memory_ownership_transition_and_migration_tests
    tests/unit/stage255_5_memory_ownership_transition_and_migration_tests.cpp
)
target_include_directories(stage255_5_memory_ownership_transition_and_migration_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage255_5_memory_ownership_transition_and_migration_tests PRIVATE winios_core)
winios_set_warnings(stage255_5_memory_ownership_transition_and_migration_tests)
add_test(NAME stage255_5_memory_ownership_transition_and_migration_tests COMMAND stage255_5_memory_ownership_transition_and_migration_tests)

add_executable(stage255_10_macho_wx_and_upstream_vector_integration_tests
    tests/unit/stage255_10_macho_wx_and_upstream_vector_integration_tests.cpp
)
target_include_directories(stage255_10_macho_wx_and_upstream_vector_integration_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage255_10_macho_wx_and_upstream_vector_integration_tests PRIVATE winios_core)
winios_set_warnings(stage255_10_macho_wx_and_upstream_vector_integration_tests)
add_test(NAME stage255_10_macho_wx_and_upstream_vector_integration_tests COMMAND stage255_10_macho_wx_and_upstream_vector_integration_tests)

add_executable(stage255_14_cpu_data_stack_and_fleh_irq_integration_tests
    tests/unit/stage255_14_cpu_data_stack_and_fleh_irq_integration_tests.cpp
)
target_include_directories(stage255_14_cpu_data_stack_and_fleh_irq_integration_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage255_14_cpu_data_stack_and_fleh_irq_integration_tests PRIVATE winios_core)
winios_set_warnings(stage255_14_cpu_data_stack_and_fleh_irq_integration_tests)
add_test(NAME stage255_14_cpu_data_stack_and_fleh_irq_integration_tests COMMAND stage255_14_cpu_data_stack_and_fleh_irq_integration_tests)

add_executable(stage255_18_trap_dispatcher_aic2_and_continuation_tests
    tests/unit/stage255_18_trap_dispatcher_aic2_and_continuation_tests.cpp
)
target_include_directories(stage255_18_trap_dispatcher_aic2_and_continuation_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage255_18_trap_dispatcher_aic2_and_continuation_tests PRIVATE winios_core)
winios_set_warnings(stage255_18_trap_dispatcher_aic2_and_continuation_tests)
add_test(NAME stage255_18_trap_dispatcher_aic2_and_continuation_tests COMMAND stage255_18_trap_dispatcher_aic2_and_continuation_tests)

add_executable(stage255_21_scheduler_boundary_smp_and_replay_tests
    tests/unit/stage255_21_scheduler_boundary_smp_and_replay_tests.cpp
)
target_include_directories(stage255_21_scheduler_boundary_smp_and_replay_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage255_21_scheduler_boundary_smp_and_replay_tests PRIVATE winios_core)
winios_set_warnings(stage255_21_scheduler_boundary_smp_and_replay_tests)
add_test(NAME stage255_21_scheduler_boundary_smp_and_replay_tests COMMAND stage255_21_scheduler_boundary_smp_and_replay_tests)

add_executable(stage255_23_operational_experiment_and_level4_gate_tests
    tests/unit/stage255_23_operational_experiment_and_level4_gate_tests.cpp
)
target_include_directories(stage255_23_operational_experiment_and_level4_gate_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage255_23_operational_experiment_and_level4_gate_tests PRIVATE winios_core)
winios_set_warnings(stage255_23_operational_experiment_and_level4_gate_tests)
add_test(NAME stage255_23_operational_experiment_and_level4_gate_tests COMMAND stage255_23_operational_experiment_and_level4_gate_tests)

add_executable(stage256_4_baseline_discrepancy_and_upstream_identity_tests
    tests/unit/stage256_4_baseline_discrepancy_and_upstream_identity_tests.cpp
)
target_include_directories(stage256_4_baseline_discrepancy_and_upstream_identity_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage256_4_baseline_discrepancy_and_upstream_identity_tests PRIVATE winios_core)
winios_set_warnings(stage256_4_baseline_discrepancy_and_upstream_identity_tests)
add_test(NAME stage256_4_baseline_discrepancy_and_upstream_identity_tests COMMAND stage256_4_baseline_discrepancy_and_upstream_identity_tests)

add_executable(stage256_8_assembly_linker_truth_and_vector_semantics_tests
    tests/unit/stage256_8_assembly_linker_truth_and_vector_semantics_tests.cpp
)
target_include_directories(stage256_8_assembly_linker_truth_and_vector_semantics_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage256_8_assembly_linker_truth_and_vector_semantics_tests PRIVATE winios_core)
winios_set_warnings(stage256_8_assembly_linker_truth_and_vector_semantics_tests)
add_test(NAME stage256_8_assembly_linker_truth_and_vector_semantics_tests COMMAND stage256_8_assembly_linker_truth_and_vector_semantics_tests)

add_executable(stage256_13_cpu_data_saved_state_and_aic2_boundary_tests
    tests/unit/stage256_13_cpu_data_saved_state_and_aic2_boundary_tests.cpp
)
target_include_directories(stage256_13_cpu_data_saved_state_and_aic2_boundary_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage256_13_cpu_data_saved_state_and_aic2_boundary_tests PRIVATE winios_core)
winios_set_warnings(stage256_13_cpu_data_saved_state_and_aic2_boundary_tests)
add_test(NAME stage256_13_cpu_data_saved_state_and_aic2_boundary_tests COMMAND stage256_13_cpu_data_saved_state_and_aic2_boundary_tests)

add_executable(stage256_18_trap_dependency_compilation_and_eret_tests
    tests/unit/stage256_18_trap_dependency_compilation_and_eret_tests.cpp
)
target_include_directories(stage256_18_trap_dependency_compilation_and_eret_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage256_18_trap_dependency_compilation_and_eret_tests PRIVATE winios_core)
winios_set_warnings(stage256_18_trap_dependency_compilation_and_eret_tests)
add_test(NAME stage256_18_trap_dependency_compilation_and_eret_tests COMMAND stage256_18_trap_dependency_compilation_and_eret_tests)

add_executable(stage256_21_smp_isolation_adversarial_and_provenance_auditor_tests
    tests/unit/stage256_21_smp_isolation_adversarial_and_provenance_auditor_tests.cpp
)
target_include_directories(stage256_21_smp_isolation_adversarial_and_provenance_auditor_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage256_21_smp_isolation_adversarial_and_provenance_auditor_tests PRIVATE winios_core)
winios_set_warnings(stage256_21_smp_isolation_adversarial_and_provenance_auditor_tests)
add_test(NAME stage256_21_smp_isolation_adversarial_and_provenance_auditor_tests COMMAND stage256_21_smp_isolation_adversarial_and_provenance_auditor_tests)

add_executable(stage256_23_end_to_end_trace_and_maturity_gate_tests
    tests/unit/stage256_23_end_to_end_trace_and_maturity_gate_tests.cpp
)
target_include_directories(stage256_23_end_to_end_trace_and_maturity_gate_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage256_23_end_to_end_trace_and_maturity_gate_tests PRIVATE winios_core)
winios_set_warnings(stage256_23_end_to_end_trace_and_maturity_gate_tests)
add_test(NAME stage256_23_end_to_end_trace_and_maturity_gate_tests COMMAND stage256_23_end_to_end_trace_and_maturity_gate_tests)

add_executable(stage257_5_saved_state_abi_and_memory_ownership_tests
    tests/unit/stage257_5_saved_state_abi_and_memory_ownership_tests.cpp
)
target_include_directories(stage257_5_saved_state_abi_and_memory_ownership_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage257_5_saved_state_abi_and_memory_ownership_tests PRIVATE winios_core)
winios_set_warnings(stage257_5_saved_state_abi_and_memory_ownership_tests)
add_test(NAME stage257_5_saved_state_abi_and_memory_ownership_tests COMMAND stage257_5_saved_state_abi_and_memory_ownership_tests)

add_executable(stage257_8_register_preservation_and_exception_entry_tests
    tests/unit/stage257_8_register_preservation_and_exception_entry_tests.cpp
)
target_include_directories(stage257_8_register_preservation_and_exception_entry_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage257_8_register_preservation_and_exception_entry_tests PRIVATE winios_core)
winios_set_warnings(stage257_8_register_preservation_and_exception_entry_tests)
add_test(NAME stage257_8_register_preservation_and_exception_entry_tests COMMAND stage257_8_register_preservation_and_exception_entry_tests)

add_executable(stage257_12_vector_staging_wx_and_vbar_tests
    tests/unit/stage257_12_vector_staging_wx_and_vbar_tests.cpp
)
target_include_directories(stage257_12_vector_staging_wx_and_vbar_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage257_12_vector_staging_wx_and_vbar_tests PRIVATE winios_core)
winios_set_warnings(stage257_12_vector_staging_wx_and_vbar_tests)
add_test(NAME stage257_12_vector_staging_wx_and_vbar_tests COMMAND stage257_12_vector_staging_wx_and_vbar_tests)

add_executable(stage257_16_aic2_ack_eoi_and_eret_lifecycle_tests
    tests/unit/stage257_16_aic2_ack_eoi_and_eret_lifecycle_tests.cpp
)
target_include_directories(stage257_16_aic2_ack_eoi_and_eret_lifecycle_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage257_16_aic2_ack_eoi_and_eret_lifecycle_tests PRIVATE winios_core)
winios_set_warnings(stage257_16_aic2_ack_eoi_and_eret_lifecycle_tests)
add_test(NAME stage257_16_aic2_ack_eoi_and_eret_lifecycle_tests COMMAND stage257_16_aic2_ack_eoi_and_eret_lifecycle_tests)

add_executable(stage257_20_image_reconciliation_smp_and_provenance_tests
    tests/unit/stage257_20_image_reconciliation_smp_and_provenance_tests.cpp
)
target_include_directories(stage257_20_image_reconciliation_smp_and_provenance_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage257_20_image_reconciliation_smp_and_provenance_tests PRIVATE winios_core)
winios_set_warnings(stage257_20_image_reconciliation_smp_and_provenance_tests)
add_test(NAME stage257_20_image_reconciliation_smp_and_provenance_tests COMMAND stage257_20_image_reconciliation_smp_and_provenance_tests)

add_executable(stage257_23_adversarial_auditor_and_maturity_gate_tests
    tests/unit/stage257_23_adversarial_auditor_and_maturity_gate_tests.cpp
)
target_include_directories(stage257_23_adversarial_auditor_and_maturity_gate_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage257_23_adversarial_auditor_and_maturity_gate_tests PRIVATE winios_core)
winios_set_warnings(stage257_23_adversarial_auditor_and_maturity_gate_tests)
add_test(NAME stage257_23_adversarial_auditor_and_maturity_gate_tests COMMAND stage257_23_adversarial_auditor_and_maturity_gate_tests)

add_executable(stage258_4_saved_state_word_count_and_integration_tests
    tests/unit/stage258_4_saved_state_word_count_and_integration_tests.cpp
)
target_include_directories(stage258_4_saved_state_word_count_and_integration_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage258_4_saved_state_word_count_and_integration_tests PRIVATE winios_core)
winios_set_warnings(stage258_4_saved_state_word_count_and_integration_tests)
add_test(NAME stage258_4_saved_state_word_count_and_integration_tests COMMAND stage258_4_saved_state_word_count_and_integration_tests)

add_executable(stage258_8_full_31_register_save_restore_tests
    tests/unit/stage258_8_full_31_register_save_restore_tests.cpp
)
target_include_directories(stage258_8_full_31_register_save_restore_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage258_8_full_31_register_save_restore_tests PRIVATE winios_core)
winios_set_warnings(stage258_8_full_31_register_save_restore_tests)
add_test(NAME stage258_8_full_31_register_save_restore_tests COMMAND stage258_8_full_31_register_save_restore_tests)

add_executable(stage258_12_interrupt_stack_nesting_and_vector_staging_tests
    tests/unit/stage258_12_interrupt_stack_nesting_and_vector_staging_tests.cpp
)
target_include_directories(stage258_12_interrupt_stack_nesting_and_vector_staging_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage258_12_interrupt_stack_nesting_and_vector_staging_tests PRIVATE winios_core)
winios_set_warnings(stage258_12_interrupt_stack_nesting_and_vector_staging_tests)
add_test(NAME stage258_12_interrupt_stack_nesting_and_vector_staging_tests COMMAND stage258_12_interrupt_stack_nesting_and_vector_staging_tests)

add_executable(stage258_16_guest_aic2_mmio_ack_eoi_tests
    tests/unit/stage258_16_guest_aic2_mmio_ack_eoi_tests.cpp
)
target_include_directories(stage258_16_guest_aic2_mmio_ack_eoi_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage258_16_guest_aic2_mmio_ack_eoi_tests PRIVATE winios_core)
winios_set_warnings(stage258_16_guest_aic2_mmio_ack_eoi_tests)
add_test(NAME stage258_16_guest_aic2_mmio_ack_eoi_tests COMMAND stage258_16_guest_aic2_mmio_ack_eoi_tests)

add_executable(stage258_20_eret_continuation_and_six_core_smp_tests
    tests/unit/stage258_20_eret_continuation_and_six_core_smp_tests.cpp
)
target_include_directories(stage258_20_eret_continuation_and_six_core_smp_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage258_20_eret_continuation_and_six_core_smp_tests PRIVATE winios_core)
winios_set_warnings(stage258_20_eret_continuation_and_six_core_smp_tests)
add_test(NAME stage258_20_eret_continuation_and_six_core_smp_tests COMMAND stage258_20_eret_continuation_and_six_core_smp_tests)

add_executable(stage258_23_adversarial_lifecycle_and_maturity_gate_tests
    tests/unit/stage258_23_adversarial_lifecycle_and_maturity_gate_tests.cpp
)
target_include_directories(stage258_23_adversarial_lifecycle_and_maturity_gate_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage258_23_adversarial_lifecycle_and_maturity_gate_tests PRIVATE winios_core)
winios_set_warnings(stage258_23_adversarial_lifecycle_and_maturity_gate_tests)
add_test(NAME stage258_23_adversarial_lifecycle_and_maturity_gate_tests COMMAND stage258_23_adversarial_lifecycle_and_maturity_gate_tests)

# ==============================================================================
# Campaign 259 Targets: Authoritative XNU Saved-State ABI, Complete Context,
# End-to-End Guest IRQ Execution & Source-to-Binary Verification (Stages 259.0 - 259.24)
# ==============================================================================

add_executable(stage259_4_upstream_abi_and_layout_verification_tests
    tests/unit/stage259_4_upstream_abi_and_layout_verification_tests.cpp
)
target_include_directories(stage259_4_upstream_abi_and_layout_verification_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage259_4_upstream_abi_and_layout_verification_tests PRIVATE winios_core)
winios_set_warnings(stage259_4_upstream_abi_and_layout_verification_tests)
add_test(NAME stage259_4_upstream_abi_and_layout_verification_tests COMMAND stage259_4_upstream_abi_and_layout_verification_tests)

add_executable(stage259_8_complete_context_save_restore_tests
    tests/unit/stage259_8_complete_context_save_restore_tests.cpp
)
target_include_directories(stage259_8_complete_context_save_restore_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage259_8_complete_context_save_restore_tests PRIVATE winios_core)
winios_set_warnings(stage259_8_complete_context_save_restore_tests)
add_test(NAME stage259_8_complete_context_save_restore_tests COMMAND stage259_8_complete_context_save_restore_tests)

add_executable(stage259_12_stack_ownership_cache_and_wx_tests
    tests/unit/stage259_12_stack_ownership_cache_and_wx_tests.cpp
)
target_include_directories(stage259_12_stack_ownership_cache_and_wx_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage259_12_stack_ownership_cache_and_wx_tests PRIVATE winios_core)
winios_set_warnings(stage259_12_stack_ownership_cache_and_wx_tests)
add_test(NAME stage259_12_stack_ownership_cache_and_wx_tests COMMAND stage259_12_stack_ownership_cache_and_wx_tests)

add_executable(stage259_16_single_end_to_end_exception_lifecycle_tests
    tests/unit/stage259_16_single_end_to_end_exception_lifecycle_tests.cpp
)
target_include_directories(stage259_16_single_end_to_end_exception_lifecycle_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage259_16_single_end_to_end_exception_lifecycle_tests PRIVATE winios_core)
winios_set_warnings(stage259_16_single_end_to_end_exception_lifecycle_tests)
add_test(NAME stage259_16_single_end_to_end_exception_lifecycle_tests COMMAND stage259_16_single_end_to_end_exception_lifecycle_tests)

add_executable(stage259_20_eret_continuation_smp_and_provenance_tests
    tests/unit/stage259_20_eret_continuation_smp_and_provenance_tests.cpp
)
target_include_directories(stage259_20_eret_continuation_smp_and_provenance_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage259_20_eret_continuation_smp_and_provenance_tests PRIVATE winios_core)
winios_set_warnings(stage259_20_eret_continuation_smp_and_provenance_tests)
add_test(NAME stage259_20_eret_continuation_smp_and_provenance_tests COMMAND stage259_20_eret_continuation_smp_and_provenance_tests)

add_executable(stage259_23_adversarial_lifecycle_and_maturity_gate_tests
    tests/unit/stage259_23_adversarial_lifecycle_and_maturity_gate_tests.cpp
)
target_include_directories(stage259_23_adversarial_lifecycle_and_maturity_gate_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage259_23_adversarial_lifecycle_and_maturity_gate_tests PRIVATE winios_core)
winios_set_warnings(stage259_23_adversarial_lifecycle_and_maturity_gate_tests)
add_test(NAME stage259_23_adversarial_lifecycle_and_maturity_gate_tests COMMAND stage259_23_adversarial_lifecycle_and_maturity_gate_tests)

# =============================================================================
# Campaign 260 Test Suites
# =============================================================================

add_executable(stage260_4_authoritative_xnu_abi_tests
    tests/unit/stage260_4_authoritative_xnu_abi_tests.cpp
)
target_include_directories(stage260_4_authoritative_xnu_abi_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage260_4_authoritative_xnu_abi_tests PRIVATE winios_core)
winios_set_warnings(stage260_4_authoritative_xnu_abi_tests)
add_test(NAME stage260_4_authoritative_xnu_abi_tests COMMAND stage260_4_authoritative_xnu_abi_tests)

add_executable(stage260_8_exception_frame_and_provenance_tests
    tests/unit/stage260_8_exception_frame_and_provenance_tests.cpp
)
target_include_directories(stage260_8_exception_frame_and_provenance_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage260_8_exception_frame_and_provenance_tests PRIVATE winios_core)
winios_set_warnings(stage260_8_exception_frame_and_provenance_tests)
add_test(NAME stage260_8_exception_frame_and_provenance_tests COMMAND stage260_8_exception_frame_and_provenance_tests)

add_executable(stage260_12_zone_allocator_foundation_tests
    tests/unit/stage260_12_zone_allocator_foundation_tests.cpp
)
target_include_directories(stage260_12_zone_allocator_foundation_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage260_12_zone_allocator_foundation_tests PRIVATE winios_core)
winios_set_warnings(stage260_12_zone_allocator_foundation_tests)
add_test(NAME stage260_12_zone_allocator_foundation_tests COMMAND stage260_12_zone_allocator_foundation_tests)

add_executable(stage260_16_timer_architecture_and_delivery_tests
    tests/unit/stage260_16_timer_architecture_and_delivery_tests.cpp
)
target_include_directories(stage260_16_timer_architecture_and_delivery_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage260_16_timer_architecture_and_delivery_tests PRIVATE winios_core)
winios_set_warnings(stage260_16_timer_architecture_and_delivery_tests)
add_test(NAME stage260_16_timer_architecture_and_delivery_tests COMMAND stage260_16_timer_architecture_and_delivery_tests)

add_executable(stage260_20_periodic_tick_and_smp_integration_tests
    tests/unit/stage260_20_periodic_tick_and_smp_integration_tests.cpp
)
target_include_directories(stage260_20_periodic_tick_and_smp_integration_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage260_20_periodic_tick_and_smp_integration_tests PRIVATE winios_core)
winios_set_warnings(stage260_20_periodic_tick_and_smp_integration_tests)
add_test(NAME stage260_20_periodic_tick_and_smp_integration_tests COMMAND stage260_20_periodic_tick_and_smp_integration_tests)

add_executable(stage260_23_adversarial_maturity_and_regression_tests
    tests/unit/stage260_23_adversarial_maturity_and_regression_tests.cpp
)
target_include_directories(stage260_23_adversarial_maturity_and_regression_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage260_23_adversarial_maturity_and_regression_tests PRIVATE winios_core)
winios_set_warnings(stage260_23_adversarial_maturity_and_regression_tests)
add_test(NAME stage260_23_adversarial_maturity_and_regression_tests COMMAND stage260_23_adversarial_maturity_and_regression_tests)

# =============================================================================
# Campaign 261 Test Suites
# =============================================================================

add_executable(stage261_5_canonical_memory_map_and_allocator_tests
    tests/unit/stage261_5_canonical_memory_map_and_allocator_tests.cpp
)
target_include_directories(stage261_5_canonical_memory_map_and_allocator_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage261_5_canonical_memory_map_and_allocator_tests PRIVATE winios_core)
winios_set_warnings(stage261_5_canonical_memory_map_and_allocator_tests)
add_test(NAME stage261_5_canonical_memory_map_and_allocator_tests COMMAND stage261_5_canonical_memory_map_and_allocator_tests)

add_executable(stage261_8_six_core_stack_and_guard_tests
    tests/unit/stage261_8_six_core_stack_and_guard_tests.cpp
)
target_include_directories(stage261_8_six_core_stack_and_guard_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage261_8_six_core_stack_and_guard_tests PRIVATE winios_core)
winios_set_warnings(stage261_8_six_core_stack_and_guard_tests)
add_test(NAME stage261_8_six_core_stack_and_guard_tests COMMAND stage261_8_six_core_stack_and_guard_tests)

add_executable(stage261_11_arm64e_pac_and_abi_tests
    tests/unit/stage261_11_arm64e_pac_and_abi_tests.cpp
)
target_include_directories(stage261_11_arm64e_pac_and_abi_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage261_11_arm64e_pac_and_abi_tests PRIVATE winios_core)
winios_set_warnings(stage261_11_arm64e_pac_and_abi_tests)
add_test(NAME stage261_11_arm64e_pac_and_abi_tests COMMAND stage261_11_arm64e_pac_and_abi_tests)

add_executable(stage261_15_exception_save_restore_and_adversarial_tests
    tests/unit/stage261_15_exception_save_restore_and_adversarial_tests.cpp
)
target_include_directories(stage261_15_exception_save_restore_and_adversarial_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage261_15_exception_save_restore_and_adversarial_tests PRIVATE winios_core)
winios_set_warnings(stage261_15_exception_save_restore_and_adversarial_tests)
add_test(NAME stage261_15_exception_save_restore_and_adversarial_tests COMMAND stage261_15_exception_save_restore_and_adversarial_tests)

add_executable(stage261_19_timer_semantics_aic2_trace_and_smp_tests
    tests/unit/stage261_19_timer_semantics_aic2_trace_and_smp_tests.cpp
)
target_include_directories(stage261_19_timer_semantics_aic2_trace_and_smp_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage261_19_timer_semantics_aic2_trace_and_smp_tests PRIVATE winios_core)
winios_set_warnings(stage261_19_timer_semantics_aic2_trace_and_smp_tests)
add_test(NAME stage261_19_timer_semantics_aic2_trace_and_smp_tests COMMAND stage261_19_timer_semantics_aic2_trace_and_smp_tests)

add_executable(stage261_23_independent_auditor_and_maturity_tests
    tests/unit/stage261_23_independent_auditor_and_maturity_tests.cpp
)
target_include_directories(stage261_23_independent_auditor_and_maturity_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage261_23_independent_auditor_and_maturity_tests PRIVATE winios_core)
winios_set_warnings(stage261_23_independent_auditor_and_maturity_tests)
add_test(NAME stage261_23_independent_auditor_and_maturity_tests COMMAND stage261_23_independent_auditor_and_maturity_tests)

# =============================================================================
# Campaign 262: Exception Context Integrity, Dual-Stack Guard Isolation,
#               Nested Exception Safety, Timer Catch-Up & Independent Verification
# =============================================================================

add_executable(stage262_6_exception_context_and_sp_tests
    tests/unit/stage262_6_exception_context_and_sp_tests.cpp
)
target_include_directories(stage262_6_exception_context_and_sp_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage262_6_exception_context_and_sp_tests PRIVATE winios_core)
winios_set_warnings(stage262_6_exception_context_and_sp_tests)
add_test(NAME stage262_6_exception_context_and_sp_tests COMMAND stage262_6_exception_context_and_sp_tests)

add_executable(stage262_11_dual_stack_guard_and_nesting_tests
    tests/unit/stage262_11_dual_stack_guard_and_nesting_tests.cpp
)
target_include_directories(stage262_11_dual_stack_guard_and_nesting_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage262_11_dual_stack_guard_and_nesting_tests PRIVATE winios_core)
winios_set_warnings(stage262_11_dual_stack_guard_and_nesting_tests)
add_test(NAME stage262_11_dual_stack_guard_and_nesting_tests COMMAND stage262_11_dual_stack_guard_and_nesting_tests)

add_executable(stage262_15_exception_binary_and_adversarial_tests
    tests/unit/stage262_15_exception_binary_and_adversarial_tests.cpp
)
target_include_directories(stage262_15_exception_binary_and_adversarial_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage262_15_exception_binary_and_adversarial_tests PRIVATE winios_core)
winios_set_warnings(stage262_15_exception_binary_and_adversarial_tests)
add_test(NAME stage262_15_exception_binary_and_adversarial_tests COMMAND stage262_15_exception_binary_and_adversarial_tests)

add_executable(stage262_18_timer_catch_up_and_coalescing_tests
    tests/unit/stage262_18_timer_catch_up_and_coalescing_tests.cpp
)
target_include_directories(stage262_18_timer_catch_up_and_coalescing_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage262_18_timer_catch_up_and_coalescing_tests PRIVATE winios_core)
winios_set_warnings(stage262_18_timer_catch_up_and_coalescing_tests)
add_test(NAME stage262_18_timer_catch_up_and_coalescing_tests COMMAND stage262_18_timer_catch_up_and_coalescing_tests)

add_executable(stage262_21_independent_auditor_and_mutation_tests
    tests/unit/stage262_21_independent_auditor_and_mutation_tests.cpp
)
target_include_directories(stage262_21_independent_auditor_and_mutation_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage262_21_independent_auditor_and_mutation_tests PRIVATE winios_core)
winios_set_warnings(stage262_21_independent_auditor_and_mutation_tests)
add_test(NAME stage262_21_independent_auditor_and_mutation_tests COMMAND stage262_21_independent_auditor_and_mutation_tests)

add_executable(stage262_24_maturity_and_regression_tests
    tests/unit/stage262_24_maturity_and_regression_tests.cpp
)
target_include_directories(stage262_24_maturity_and_regression_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage262_24_maturity_and_regression_tests PRIVATE winios_core)
winios_set_warnings(stage262_24_maturity_and_regression_tests)
add_test(NAME stage262_24_maturity_and_regression_tests COMMAND stage262_24_maturity_and_regression_tests)

# =============================================================================
# Campaign 263: Dual-Origin Exception Integrity, PAC Frames, Nested Safety,
#               Timer Overflow Hardening & Binary Provenance
# =============================================================================

add_executable(stage263_4_abi_pac_profiles_and_frame_layout_tests
    tests/unit/stage263_4_abi_pac_profiles_and_frame_layout_tests.cpp
)
target_include_directories(stage263_4_abi_pac_profiles_and_frame_layout_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage263_4_abi_pac_profiles_and_frame_layout_tests PRIVATE winios_core)
winios_set_warnings(stage263_4_abi_pac_profiles_and_frame_layout_tests)
add_test(NAME stage263_4_abi_pac_profiles_and_frame_layout_tests COMMAND stage263_4_abi_pac_profiles_and_frame_layout_tests)

add_executable(stage263_11_dual_origin_pac_and_adversarial_tests
    tests/unit/stage263_11_dual_origin_pac_and_adversarial_tests.cpp
)
target_include_directories(stage263_11_dual_origin_pac_and_adversarial_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage263_11_dual_origin_pac_and_adversarial_tests PRIVATE winios_core)
winios_set_warnings(stage263_11_dual_origin_pac_and_adversarial_tests)
add_test(NAME stage263_11_dual_origin_pac_and_adversarial_tests COMMAND stage263_11_dual_origin_pac_and_adversarial_tests)

add_executable(stage263_14_nested_exception_and_auditor_diagnostic_tests
    tests/unit/stage263_14_nested_exception_and_auditor_diagnostic_tests.cpp
)
target_include_directories(stage263_14_nested_exception_and_auditor_diagnostic_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage263_14_nested_exception_and_auditor_diagnostic_tests PRIVATE winios_core)
winios_set_warnings(stage263_14_nested_exception_and_auditor_diagnostic_tests)
add_test(NAME stage263_14_nested_exception_and_auditor_diagnostic_tests COMMAND stage263_14_nested_exception_and_auditor_diagnostic_tests)

add_executable(stage263_16_memory_map_allocator_and_adversarial_tests
    tests/unit/stage263_16_memory_map_allocator_and_adversarial_tests.cpp
)
target_include_directories(stage263_16_memory_map_allocator_and_adversarial_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage263_16_memory_map_allocator_and_adversarial_tests PRIVATE winios_core)
winios_set_warnings(stage263_16_memory_map_allocator_and_adversarial_tests)
add_test(NAME stage263_16_memory_map_allocator_and_adversarial_tests COMMAND stage263_16_memory_map_allocator_and_adversarial_tests)

add_executable(stage263_20_timer_hardening_oracle_and_aic2_tests
    tests/unit/stage263_20_timer_hardening_oracle_and_aic2_tests.cpp
)
target_include_directories(stage263_20_timer_hardening_oracle_and_aic2_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage263_20_timer_hardening_oracle_and_aic2_tests PRIVATE winios_core)
winios_set_warnings(stage263_20_timer_hardening_oracle_and_aic2_tests)
add_test(NAME stage263_20_timer_hardening_oracle_and_aic2_tests COMMAND stage263_20_timer_hardening_oracle_and_aic2_tests)

add_executable(stage263_24_six_core_provenance_and_maturity_tests
    tests/unit/stage263_24_six_core_provenance_and_maturity_tests.cpp
)
target_include_directories(stage263_24_six_core_provenance_and_maturity_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage263_24_six_core_provenance_and_maturity_tests PRIVATE winios_core)
winios_set_warnings(stage263_24_six_core_provenance_and_maturity_tests)
add_test(NAME stage263_24_six_core_provenance_and_maturity_tests COMMAND stage263_24_six_core_provenance_and_maturity_tests)

# =============================================================================
# Campaign 264: Independent ARM64/ARM64e ABI Verification, PAC State Integrity,
#               Exception Binary Conformance, Memory Ownership & Reproducible Evidence
# =============================================================================

add_executable(stage264_6_abi_upstream_audit_and_authoritative_frame_tests
    tests/unit/stage264_6_abi_upstream_audit_and_authoritative_frame_tests.cpp
)
target_include_directories(stage264_6_abi_upstream_audit_and_authoritative_frame_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage264_6_abi_upstream_audit_and_authoritative_frame_tests PRIVATE winios_core)
winios_set_warnings(stage264_6_abi_upstream_audit_and_authoritative_frame_tests)
add_test(NAME stage264_6_abi_upstream_audit_and_authoritative_frame_tests COMMAND stage264_6_abi_upstream_audit_and_authoritative_frame_tests)

add_executable(stage264_12_dual_origin_entry_restore_and_oracle_tests
    tests/unit/stage264_12_dual_origin_entry_restore_and_oracle_tests.cpp
)
target_include_directories(stage264_12_dual_origin_entry_restore_and_oracle_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage264_12_dual_origin_entry_restore_and_oracle_tests PRIVATE winios_core)
winios_set_warnings(stage264_12_dual_origin_entry_restore_and_oracle_tests)
add_test(NAME stage264_12_dual_origin_entry_restore_and_oracle_tests COMMAND stage264_12_dual_origin_entry_restore_and_oracle_tests)

add_executable(stage264_14_nested_daif_and_stack_high_water_tests
    tests/unit/stage264_14_nested_daif_and_stack_high_water_tests.cpp
)
target_include_directories(stage264_14_nested_daif_and_stack_high_water_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage264_14_nested_daif_and_stack_high_water_tests PRIVATE winios_core)
winios_set_warnings(stage264_14_nested_daif_and_stack_high_water_tests)
add_test(NAME stage264_14_nested_daif_and_stack_high_water_tests COMMAND stage264_14_nested_daif_and_stack_high_water_tests)

add_executable(stage264_16_memory_migration_and_ownership_allocator_tests
    tests/unit/stage264_16_memory_migration_and_ownership_allocator_tests.cpp
)
target_include_directories(stage264_16_memory_migration_and_ownership_allocator_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage264_16_memory_migration_and_ownership_allocator_tests PRIVATE winios_core)
winios_set_warnings(stage264_16_memory_migration_and_ownership_allocator_tests)
add_test(NAME stage264_16_memory_migration_and_ownership_allocator_tests COMMAND stage264_16_memory_migration_and_ownership_allocator_tests)

add_executable(stage264_20_timer_property_testing_and_aic2_trace_tests
    tests/unit/stage264_20_timer_property_testing_and_aic2_trace_tests.cpp
)
target_include_directories(stage264_20_timer_property_testing_and_aic2_trace_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage264_20_timer_property_testing_and_aic2_trace_tests PRIVATE winios_core)
winios_set_warnings(stage264_20_timer_property_testing_and_aic2_trace_tests)
add_test(NAME stage264_20_timer_property_testing_and_aic2_trace_tests COMMAND stage264_20_timer_property_testing_and_aic2_trace_tests)

add_executable(stage264_24_six_core_mutation_campaign_and_maturity_tests
    tests/unit/stage264_24_six_core_mutation_campaign_and_maturity_tests.cpp
)
target_include_directories(stage264_24_six_core_mutation_campaign_and_maturity_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage264_24_six_core_mutation_campaign_and_maturity_tests PRIVATE winios_core)
winios_set_warnings(stage264_24_six_core_mutation_campaign_and_maturity_tests)
add_test(NAME stage264_24_six_core_mutation_campaign_and_maturity_tests COMMAND stage264_24_six_core_mutation_campaign_and_maturity_tests)

# =============================================================================
# Campaign 265: ARM64 Instruction-Encoding Recovery, Six-Core Stack Geometry
#               PAC ABI Truth, Exception Reproduction & Binary Provenance
# =============================================================================

add_executable(stage265_4_instruction_decoder_and_encoding_recovery_tests
    tests/unit/stage265_4_instruction_decoder_and_encoding_recovery_tests.cpp
)
target_include_directories(stage265_4_instruction_decoder_and_encoding_recovery_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage265_4_instruction_decoder_and_encoding_recovery_tests PRIVATE winios_core)
winios_set_warnings(stage265_4_instruction_decoder_and_encoding_recovery_tests)
add_test(NAME stage265_4_instruction_decoder_and_encoding_recovery_tests COMMAND stage265_4_instruction_decoder_and_encoding_recovery_tests)

add_executable(stage265_7_pac_abi_truth_and_frame_policy_tests
    tests/unit/stage265_7_pac_abi_truth_and_frame_policy_tests.cpp
)
target_include_directories(stage265_7_pac_abi_truth_and_frame_policy_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage265_7_pac_abi_truth_and_frame_policy_tests PRIVATE winios_core)
winios_set_warnings(stage265_7_pac_abi_truth_and_frame_policy_tests)
add_test(NAME stage265_7_pac_abi_truth_and_frame_policy_tests COMMAND stage265_7_pac_abi_truth_and_frame_policy_tests)

add_executable(stage265_12_reconstructed_stack_geometry_and_ownership_tests
    tests/unit/stage265_12_reconstructed_stack_geometry_and_ownership_tests.cpp
)
target_include_directories(stage265_12_reconstructed_stack_geometry_and_ownership_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage265_12_reconstructed_stack_geometry_and_ownership_tests PRIVATE winios_core)
winios_set_warnings(stage265_12_reconstructed_stack_geometry_and_ownership_tests)
add_test(NAME stage265_12_reconstructed_stack_geometry_and_ownership_tests COMMAND stage265_12_reconstructed_stack_geometry_and_ownership_tests)

add_executable(stage265_17_corrected_entry_restore_and_state_oracle_tests
    tests/unit/stage265_17_corrected_entry_restore_and_state_oracle_tests.cpp
)
target_include_directories(stage265_17_corrected_entry_restore_and_state_oracle_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage265_17_corrected_entry_restore_and_state_oracle_tests PRIVATE winios_core)
winios_set_warnings(stage265_17_corrected_entry_restore_and_state_oracle_tests)
add_test(NAME stage265_17_corrected_entry_restore_and_state_oracle_tests COMMAND stage265_17_corrected_entry_restore_and_state_oracle_tests)

add_executable(stage265_21_timer_independent_oracle_and_aic2_trace_tests
    tests/unit/stage265_21_timer_independent_oracle_and_aic2_trace_tests.cpp
)
target_include_directories(stage265_21_timer_independent_oracle_and_aic2_trace_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage265_21_timer_independent_oracle_and_aic2_trace_tests PRIVATE winios_core)
winios_set_warnings(stage265_21_timer_independent_oracle_and_aic2_trace_tests)
add_test(NAME stage265_21_timer_independent_oracle_and_aic2_trace_tests COMMAND stage265_21_timer_independent_oracle_and_aic2_trace_tests)

add_executable(stage265_24_mutation_campaign_provenance_and_maturity_tests
    tests/unit/stage265_24_mutation_campaign_provenance_and_maturity_tests.cpp
)
target_include_directories(stage265_24_mutation_campaign_provenance_and_maturity_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage265_24_mutation_campaign_provenance_and_maturity_tests PRIVATE winios_core)
winios_set_warnings(stage265_24_mutation_campaign_provenance_and_maturity_tests)
add_test(NAME stage265_24_mutation_campaign_provenance_and_maturity_tests COMMAND stage265_24_mutation_campaign_provenance_and_maturity_tests)

# -----------------------------------------------------------------------------
# Campaign 266: Stages 266.0 - 266.24 Engineering Test Targets
# -----------------------------------------------------------------------------
add_executable(stage266_5_el1_stack_guard_enforcement_and_entry_restore_tests
    tests/unit/stage266_5_el1_stack_guard_enforcement_and_entry_restore_tests.cpp
)
target_include_directories(stage266_5_el1_stack_guard_enforcement_and_entry_restore_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage266_5_el1_stack_guard_enforcement_and_entry_restore_tests PRIVATE winios_core)
winios_set_warnings(stage266_5_el1_stack_guard_enforcement_and_entry_restore_tests)
add_test(NAME stage266_5_el1_stack_guard_enforcement_and_entry_restore_tests COMMAND stage266_5_el1_stack_guard_enforcement_and_entry_restore_tests)

add_executable(stage266_10_512_frame_inventory_migration_and_allocator_tests
    tests/unit/stage266_10_512_frame_inventory_migration_and_allocator_tests.cpp
)
target_include_directories(stage266_10_512_frame_inventory_migration_and_allocator_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage266_10_512_frame_inventory_migration_and_allocator_tests PRIVATE winios_core)
winios_set_warnings(stage266_10_512_frame_inventory_migration_and_allocator_tests)
add_test(NAME stage266_10_512_frame_inventory_migration_and_allocator_tests COMMAND stage266_10_512_frame_inventory_migration_and_allocator_tests)

add_executable(stage266_13_pac_jophash_semantics_and_instruction_decoder_tests
    tests/unit/stage266_13_pac_jophash_semantics_and_instruction_decoder_tests.cpp
)
target_include_directories(stage266_13_pac_jophash_semantics_and_instruction_decoder_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage266_13_pac_jophash_semantics_and_instruction_decoder_tests PRIVATE winios_core)
winios_set_warnings(stage266_13_pac_jophash_semantics_and_instruction_decoder_tests)
add_test(NAME stage266_13_pac_jophash_semantics_and_instruction_decoder_tests COMMAND stage266_13_pac_jophash_semantics_and_instruction_decoder_tests)

add_executable(stage266_16_saved_state_oracle_daif_and_separate_highwater_tests
    tests/unit/stage266_16_saved_state_oracle_daif_and_separate_highwater_tests.cpp
)
target_include_directories(stage266_16_saved_state_oracle_daif_and_separate_highwater_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage266_16_saved_state_oracle_daif_and_separate_highwater_tests PRIVATE winios_core)
winios_set_warnings(stage266_16_saved_state_oracle_daif_and_separate_highwater_tests)
add_test(NAME stage266_16_saved_state_oracle_daif_and_separate_highwater_tests COMMAND stage266_16_saved_state_oracle_daif_and_separate_highwater_tests)

add_executable(stage266_20_timer_oracle_aic2_mapping_and_six_core_tests
    tests/unit/stage266_20_timer_oracle_aic2_mapping_and_six_core_tests.cpp
)
target_include_directories(stage266_20_timer_oracle_aic2_mapping_and_six_core_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage266_20_timer_oracle_aic2_mapping_and_six_core_tests PRIVATE winios_core)
winios_set_warnings(stage266_20_timer_oracle_aic2_mapping_and_six_core_tests)
add_test(NAME stage266_20_timer_oracle_aic2_mapping_and_six_core_tests COMMAND stage266_20_timer_oracle_aic2_mapping_and_six_core_tests)

add_executable(stage266_24_provenance_mutation_campaign_and_maturity_tests
    tests/unit/stage266_24_provenance_mutation_campaign_and_maturity_tests.cpp
)
target_include_directories(stage266_24_provenance_mutation_campaign_and_maturity_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage266_24_provenance_mutation_campaign_and_maturity_tests PRIVATE winios_core)
winios_set_warnings(stage266_24_provenance_mutation_campaign_and_maturity_tests)
add_test(NAME stage266_24_provenance_mutation_campaign_and_maturity_tests COMMAND stage266_24_provenance_mutation_campaign_and_maturity_tests)

add_executable(stage266_boot_mmu_architecture_page_walks_and_tlb_tests
    tests/unit/stage266_boot_mmu_architecture_page_walks_and_tlb_tests.cpp
)
target_include_directories(stage266_boot_mmu_architecture_page_walks_and_tlb_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage266_boot_mmu_architecture_page_walks_and_tlb_tests PRIVATE winios_core)
winios_set_warnings(stage266_boot_mmu_architecture_page_walks_and_tlb_tests)
add_test(NAME stage266_boot_mmu_architecture_page_walks_and_tlb_tests COMMAND stage266_boot_mmu_architecture_page_walks_and_tlb_tests)

add_executable(stage266_boot_kernel_image_entry_and_early_initialization_tests
    tests/unit/stage266_boot_kernel_image_entry_and_early_initialization_tests.cpp
)
target_include_directories(stage266_boot_kernel_image_entry_and_early_initialization_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage266_boot_kernel_image_entry_and_early_initialization_tests PRIVATE winios_core)
winios_set_warnings(stage266_boot_kernel_image_entry_and_early_initialization_tests)
add_test(NAME stage266_boot_kernel_image_entry_and_early_initialization_tests COMMAND stage266_boot_kernel_image_entry_and_early_initialization_tests)

add_executable(stage266_boot_exception_aic2_timer_and_memory_services_tests
    tests/unit/stage266_boot_exception_aic2_timer_and_memory_services_tests.cpp
)
target_include_directories(stage266_boot_exception_aic2_timer_and_memory_services_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage266_boot_exception_aic2_timer_and_memory_services_tests PRIVATE winios_core)
winios_set_warnings(stage266_boot_exception_aic2_timer_and_memory_services_tests)
add_test(NAME stage266_boot_exception_aic2_timer_and_memory_services_tests COMMAND stage266_boot_exception_aic2_timer_and_memory_services_tests)

add_executable(stage266_boot_instruction_coverage_and_thread_milestone_tests
    tests/unit/stage266_boot_instruction_coverage_and_thread_milestone_tests.cpp
)
target_include_directories(stage266_boot_instruction_coverage_and_thread_milestone_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage266_boot_instruction_coverage_and_thread_milestone_tests PRIVATE winios_core)
winios_set_warnings(stage266_boot_instruction_coverage_and_thread_milestone_tests)
add_test(NAME stage266_boot_instruction_coverage_and_thread_milestone_tests COMMAND stage266_boot_instruction_coverage_and_thread_milestone_tests)

add_executable(stage266_boot_autonomous_audit_smp_and_end_to_end_tests
    tests/unit/stage266_boot_autonomous_audit_smp_and_end_to_end_tests.cpp
)
target_include_directories(stage266_boot_autonomous_audit_smp_and_end_to_end_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage266_boot_autonomous_audit_smp_and_end_to_end_tests PRIVATE winios_core)
winios_set_warnings(stage266_boot_autonomous_audit_smp_and_end_to_end_tests)
add_test(NAME stage266_boot_autonomous_audit_smp_and_end_to_end_tests COMMAND stage266_boot_autonomous_audit_smp_and_end_to_end_tests)

add_executable(stage266_boot_independent_auditor_adversarial_and_maturity_tests
    tests/unit/stage266_boot_independent_auditor_adversarial_and_maturity_tests.cpp
)
target_include_directories(stage266_boot_independent_auditor_adversarial_and_maturity_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage266_boot_independent_auditor_adversarial_and_maturity_tests PRIVATE winios_core)
winios_set_warnings(stage266_boot_independent_auditor_adversarial_and_maturity_tests)
add_test(NAME stage266_boot_independent_auditor_adversarial_and_maturity_tests COMMAND stage266_boot_independent_auditor_adversarial_and_maturity_tests)

# ==============================================================================
# Campaign 267 Targets (Stages 267.0 - 267.24)
# ==============================================================================
add_executable(stage267_boot_handoff_and_canonical_memory_tests
    tests/unit/stage267_boot_handoff_and_canonical_memory_tests.cpp
)
target_include_directories(stage267_boot_handoff_and_canonical_memory_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage267_boot_handoff_and_canonical_memory_tests PRIVATE winios_core)
winios_set_warnings(stage267_boot_handoff_and_canonical_memory_tests)
add_test(NAME stage267_boot_handoff_and_canonical_memory_tests COMMAND stage267_boot_handoff_and_canonical_memory_tests)

add_executable(stage267_mmu_geometry_and_page_walk_tests
    tests/unit/stage267_mmu_geometry_and_page_walk_tests.cpp
)
target_include_directories(stage267_mmu_geometry_and_page_walk_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage267_mmu_geometry_and_page_walk_tests PRIVATE winios_core)
winios_set_warnings(stage267_mmu_geometry_and_page_walk_tests)
add_test(NAME stage267_mmu_geometry_and_page_walk_tests COMMAND stage267_mmu_geometry_and_page_walk_tests)

add_executable(stage267_macho_provenance_and_execution_trace_tests
    tests/unit/stage267_macho_provenance_and_execution_trace_tests.cpp
)
target_include_directories(stage267_macho_provenance_and_execution_trace_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage267_macho_provenance_and_execution_trace_tests PRIVATE winios_core)
winios_set_warnings(stage267_macho_provenance_and_execution_trace_tests)
add_test(NAME stage267_macho_provenance_and_execution_trace_tests COMMAND stage267_macho_provenance_and_execution_trace_tests)

add_executable(stage267_exception_aic2_wfi_and_reproduction_tests
    tests/unit/stage267_exception_aic2_wfi_and_reproduction_tests.cpp
)
target_include_directories(stage267_exception_aic2_wfi_and_reproduction_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage267_exception_aic2_wfi_and_reproduction_tests PRIVATE winios_core)
winios_set_warnings(stage267_exception_aic2_wfi_and_reproduction_tests)
add_test(NAME stage267_exception_aic2_wfi_and_reproduction_tests COMMAND stage267_exception_aic2_wfi_and_reproduction_tests)

add_executable(stage267_auditor_adversarial_and_certification_tests
    tests/unit/stage267_auditor_adversarial_and_certification_tests.cpp
)
target_include_directories(stage267_auditor_adversarial_and_certification_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage267_auditor_adversarial_and_certification_tests PRIVATE winios_core)
winios_set_warnings(stage267_auditor_adversarial_and_certification_tests)
add_test(NAME stage267_auditor_adversarial_and_certification_tests COMMAND stage267_auditor_adversarial_and_certification_tests)

# ==============================================================================
# Campaign 268 Targets (Stages 268.0 - 268.24)
# ==============================================================================
add_executable(stage268_ancestry_inventory_and_memory_tests
    tests/unit/stage268_ancestry_inventory_and_memory_tests.cpp
)
target_include_directories(stage268_ancestry_inventory_and_memory_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage268_ancestry_inventory_and_memory_tests PRIVATE winios_core)
winios_set_warnings(stage268_ancestry_inventory_and_memory_tests)
add_test(NAME stage268_ancestry_inventory_and_memory_tests COMMAND stage268_ancestry_inventory_and_memory_tests)

add_executable(stage268_mmu_geometry_decoder_and_tlb_tests
    tests/unit/stage268_mmu_geometry_decoder_and_tlb_tests.cpp
)
target_include_directories(stage268_mmu_geometry_decoder_and_tlb_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage268_mmu_geometry_decoder_and_tlb_tests PRIVATE winios_core)
winios_set_warnings(stage268_mmu_geometry_decoder_and_tlb_tests)
add_test(NAME stage268_mmu_geometry_decoder_and_tlb_tests COMMAND stage268_mmu_geometry_decoder_and_tlb_tests)

add_executable(stage268_macho_provenance_entry_and_trace_tests
    tests/unit/stage268_macho_provenance_entry_and_trace_tests.cpp
)
target_include_directories(stage268_macho_provenance_entry_and_trace_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage268_macho_provenance_entry_and_trace_tests PRIVATE winios_core)
winios_set_warnings(stage268_macho_provenance_entry_and_trace_tests)
add_test(NAME stage268_macho_provenance_entry_and_trace_tests COMMAND stage268_macho_provenance_entry_and_trace_tests)

add_executable(stage268_milestones_wfi_aic2_and_continuation_tests
    tests/unit/stage268_milestones_wfi_aic2_and_continuation_tests.cpp
)
target_include_directories(stage268_milestones_wfi_aic2_and_continuation_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage268_milestones_wfi_aic2_and_continuation_tests PRIVATE winios_core)
winios_set_warnings(stage268_milestones_wfi_aic2_and_continuation_tests)
add_test(NAME stage268_milestones_wfi_aic2_and_continuation_tests COMMAND stage268_milestones_wfi_aic2_and_continuation_tests)

add_executable(stage268_continuation_scheduler_auditor_and_adversarial_tests
    tests/unit/stage268_continuation_scheduler_auditor_and_adversarial_tests.cpp
)
target_include_directories(stage268_continuation_scheduler_auditor_and_adversarial_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage268_continuation_scheduler_auditor_and_adversarial_tests PRIVATE winios_core)
winios_set_warnings(stage268_continuation_scheduler_auditor_and_adversarial_tests)
add_test(NAME stage268_continuation_scheduler_auditor_and_adversarial_tests COMMAND stage268_continuation_scheduler_auditor_and_adversarial_tests)

# ==============================================================================
# Campaign 269 Targets (Stages 269.0 - 269.24)
# ==============================================================================
add_executable(stage269_ancestry_inventory_wfi_and_trace_tests
    tests/unit/stage269_ancestry_inventory_wfi_and_trace_tests.cpp
)
target_include_directories(stage269_ancestry_inventory_wfi_and_trace_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage269_ancestry_inventory_wfi_and_trace_tests PRIVATE winios_core)
winios_set_warnings(stage269_ancestry_inventory_wfi_and_trace_tests)
add_test(NAME stage269_ancestry_inventory_wfi_and_trace_tests COMMAND stage269_ancestry_inventory_wfi_and_trace_tests)

add_executable(stage269_interrupt_vector_and_lifecycle_tests
    tests/unit/stage269_interrupt_vector_and_lifecycle_tests.cpp
)
target_include_directories(stage269_interrupt_vector_and_lifecycle_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage269_interrupt_vector_and_lifecycle_tests PRIVATE winios_core)
winios_set_warnings(stage269_interrupt_vector_and_lifecycle_tests)
add_test(NAME stage269_interrupt_vector_and_lifecycle_tests COMMAND stage269_interrupt_vector_and_lifecycle_tests)

add_executable(stage269_xnu_continuation_linkage_and_provenance_tests
    tests/unit/stage269_xnu_continuation_linkage_and_provenance_tests.cpp
)
target_include_directories(stage269_xnu_continuation_linkage_and_provenance_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage269_xnu_continuation_linkage_and_provenance_tests PRIVATE winios_core)
winios_set_warnings(stage269_xnu_continuation_linkage_and_provenance_tests)
add_test(NAME stage269_xnu_continuation_linkage_and_provenance_tests COMMAND stage269_xnu_continuation_linkage_and_provenance_tests)

add_executable(stage269_memory_map_wx_mmu_and_abi_tests
    tests/unit/stage269_memory_map_wx_mmu_and_abi_tests.cpp
)
target_include_directories(stage269_memory_map_wx_mmu_and_abi_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage269_memory_map_wx_mmu_and_abi_tests PRIVATE winios_core)
winios_set_warnings(stage269_memory_map_wx_mmu_and_abi_tests)
add_test(NAME stage269_memory_map_wx_mmu_and_abi_tests COMMAND stage269_memory_map_wx_mmu_and_abi_tests)

add_executable(stage269_replay_adversarial_auditor_and_maturity_tests
    tests/unit/stage269_replay_adversarial_auditor_and_maturity_tests.cpp
)
target_include_directories(stage269_replay_adversarial_auditor_and_maturity_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage269_replay_adversarial_auditor_and_maturity_tests PRIVATE winios_core)
winios_set_warnings(stage269_replay_adversarial_auditor_and_maturity_tests)
add_test(NAME stage269_replay_adversarial_auditor_and_maturity_tests COMMAND stage269_replay_adversarial_auditor_and_maturity_tests)

# ==============================================================================
# Campaign 270 Targets (Stages 270.0 - 270.24)
# ==============================================================================
add_executable(stage270_baseline_inventory_and_sources_tests
    tests/unit/stage270_baseline_inventory_and_sources_tests.cpp
)
target_include_directories(stage270_baseline_inventory_and_sources_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage270_baseline_inventory_and_sources_tests PRIVATE winios_core)
winios_set_warnings(stage270_baseline_inventory_and_sources_tests)
add_test(NAME stage270_baseline_inventory_and_sources_tests COMMAND stage270_baseline_inventory_and_sources_tests)

add_executable(stage270_thread_structures_and_profiles_tests
    tests/unit/stage270_thread_structures_and_profiles_tests.cpp
)
target_include_directories(stage270_thread_structures_and_profiles_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage270_thread_structures_and_profiles_tests PRIVATE winios_core)
winios_set_warnings(stage270_thread_structures_and_profiles_tests)
add_test(NAME stage270_thread_structures_and_profiles_tests COMMAND stage270_thread_structures_and_profiles_tests)

add_executable(stage270_context_switch_and_continuation_tests
    tests/unit/stage270_context_switch_and_continuation_tests.cpp
)
target_include_directories(stage270_context_switch_and_continuation_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage270_context_switch_and_continuation_tests PRIVATE winios_core)
winios_set_warnings(stage270_context_switch_and_continuation_tests)
add_test(NAME stage270_context_switch_and_continuation_tests COMMAND stage270_context_switch_and_continuation_tests)

add_executable(stage270_scheduler_timer_mmu_and_arm64e_tests
    tests/unit/stage270_scheduler_timer_mmu_and_arm64e_tests.cpp
)
target_include_directories(stage270_scheduler_timer_mmu_and_arm64e_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage270_scheduler_timer_mmu_and_arm64e_tests PRIVATE winios_core)
winios_set_warnings(stage270_scheduler_timer_mmu_and_arm64e_tests)
add_test(NAME stage270_scheduler_timer_mmu_and_arm64e_tests COMMAND stage270_scheduler_timer_mmu_and_arm64e_tests)

add_executable(stage270_provenance_oracle_adversarial_and_maturity_tests
    tests/unit/stage270_provenance_oracle_adversarial_and_maturity_tests.cpp
)
target_include_directories(stage270_provenance_oracle_adversarial_and_maturity_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage270_provenance_oracle_adversarial_and_maturity_tests PRIVATE winios_core)
winios_set_warnings(stage270_provenance_oracle_adversarial_and_maturity_tests)
add_test(NAME stage270_provenance_oracle_adversarial_and_maturity_tests COMMAND stage270_provenance_oracle_adversarial_and_maturity_tests)

# ==============================================================================
# Campaign 271 Targets (Stages 271.0 - 271.24)
# ==============================================================================
add_executable(stage271_baseline_inventory_and_sources_tests
    tests/unit/stage271_baseline_inventory_and_sources_tests.cpp
)
target_include_directories(stage271_baseline_inventory_and_sources_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage271_baseline_inventory_and_sources_tests PRIVATE winios_core)
winios_set_warnings(stage271_baseline_inventory_and_sources_tests)
add_test(NAME stage271_baseline_inventory_and_sources_tests COMMAND stage271_baseline_inventory_and_sources_tests)

add_executable(stage271_dependencies_and_control_flow_tests
    tests/unit/stage271_dependencies_and_control_flow_tests.cpp
)
target_include_directories(stage271_dependencies_and_control_flow_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage271_dependencies_and_control_flow_tests PRIVATE winios_core)
winios_set_warnings(stage271_dependencies_and_control_flow_tests)
add_test(NAME stage271_dependencies_and_control_flow_tests COMMAND stage271_dependencies_and_control_flow_tests)

add_executable(stage271_prerequisites_and_instruction_tests
    tests/unit/stage271_prerequisites_and_instruction_tests.cpp
)
target_include_directories(stage271_prerequisites_and_instruction_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage271_prerequisites_and_instruction_tests PRIVATE winios_core)
winios_set_warnings(stage271_prerequisites_and_instruction_tests)
add_test(NAME stage271_prerequisites_and_instruction_tests COMMAND stage271_prerequisites_and_instruction_tests)

add_executable(stage271_execution_trace_and_continuation_tests
    tests/unit/stage271_execution_trace_and_continuation_tests.cpp
)
target_include_directories(stage271_execution_trace_and_continuation_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage271_execution_trace_and_continuation_tests PRIVATE winios_core)
winios_set_warnings(stage271_execution_trace_and_continuation_tests)
add_test(NAME stage271_execution_trace_and_continuation_tests COMMAND stage271_execution_trace_and_continuation_tests)

add_executable(stage271_profiles_oracle_adversarial_maturity_tests
    tests/unit/stage271_profiles_oracle_adversarial_maturity_tests.cpp
)
target_include_directories(stage271_profiles_oracle_adversarial_maturity_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage271_profiles_oracle_adversarial_maturity_tests PRIVATE winios_core)
winios_set_warnings(stage271_profiles_oracle_adversarial_maturity_tests)
add_test(NAME stage271_profiles_oracle_adversarial_maturity_tests COMMAND stage271_profiles_oracle_adversarial_maturity_tests)

# ==============================================================================
# Campaign 272 Targets (Stages 272.0 - 272.24)
# ==============================================================================
add_executable(stage272_baseline_sources_and_assym_tests
    tests/unit/stage272_baseline_sources_and_assym_tests.cpp
)
target_include_directories(stage272_baseline_sources_and_assym_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage272_baseline_sources_and_assym_tests PRIVATE winios_core)
winios_set_warnings(stage272_baseline_sources_and_assym_tests)
add_test(NAME stage272_baseline_sources_and_assym_tests COMMAND stage272_baseline_sources_and_assym_tests)

add_executable(stage272_tpidr_state_contract_and_callers_tests
    tests/unit/stage272_tpidr_state_contract_and_callers_tests.cpp
)
target_include_directories(stage272_tpidr_state_contract_and_callers_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage272_tpidr_state_contract_and_callers_tests PRIVATE winios_core)
winios_set_warnings(stage272_tpidr_state_contract_and_callers_tests)
add_test(NAME stage272_tpidr_state_contract_and_callers_tests COMMAND stage272_tpidr_state_contract_and_callers_tests)

add_executable(stage272_instruction_encoding_and_processor_tests
    tests/unit/stage272_instruction_encoding_and_processor_tests.cpp
)
target_include_directories(stage272_instruction_encoding_and_processor_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage272_instruction_encoding_and_processor_tests PRIVATE winios_core)
winios_set_warnings(stage272_instruction_encoding_and_processor_tests)
add_test(NAME stage272_instruction_encoding_and_processor_tests COMMAND stage272_instruction_encoding_and_processor_tests)

add_executable(stage272_continuation_execution_and_stacks_tests
    tests/unit/stage272_continuation_execution_and_stacks_tests.cpp
)
target_include_directories(stage272_continuation_execution_and_stacks_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage272_continuation_execution_and_stacks_tests PRIVATE winios_core)
winios_set_warnings(stage272_continuation_execution_and_stacks_tests)
add_test(NAME stage272_continuation_execution_and_stacks_tests COMMAND stage272_continuation_execution_and_stacks_tests)

add_executable(stage272_scheduler_mutations_and_maturity_tests
    tests/unit/stage272_scheduler_mutations_and_maturity_tests.cpp
)
target_include_directories(stage272_scheduler_mutations_and_maturity_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage272_scheduler_mutations_and_maturity_tests PRIVATE winios_core)
winios_set_warnings(stage272_scheduler_mutations_and_maturity_tests)
add_test(NAME stage272_scheduler_mutations_and_maturity_tests COMMAND stage272_scheduler_mutations_and_maturity_tests)

# ==============================================================================
# Campaign 273 Targets (Stages 273.0 - 273.24)
# ==============================================================================
add_executable(stage273_baseline_sources_and_assym_tests
    tests/unit/stage273_baseline_sources_and_assym_tests.cpp
)
target_include_directories(stage273_baseline_sources_and_assym_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage273_baseline_sources_and_assym_tests PRIVATE winios_core)
winios_set_warnings(stage273_baseline_sources_and_assym_tests)
add_test(NAME stage273_baseline_sources_and_assym_tests COMMAND stage273_baseline_sources_and_assym_tests)

add_executable(stage273_tpidr_lifecycle_contract_and_callers_tests
    tests/unit/stage273_tpidr_lifecycle_contract_and_callers_tests.cpp
)
target_include_directories(stage273_tpidr_lifecycle_contract_and_callers_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage273_tpidr_lifecycle_contract_and_callers_tests PRIVATE winios_core)
winios_set_warnings(stage273_tpidr_lifecycle_contract_and_callers_tests)
add_test(NAME stage273_tpidr_lifecycle_contract_and_callers_tests COMMAND stage273_tpidr_lifecycle_contract_and_callers_tests)

add_executable(stage273_assembly_disassembly_and_architecture_tests
    tests/unit/stage273_assembly_disassembly_and_architecture_tests.cpp
)
target_include_directories(stage273_assembly_disassembly_and_architecture_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage273_assembly_disassembly_and_architecture_tests PRIVATE winios_core)
winios_set_warnings(stage273_assembly_disassembly_and_architecture_tests)
add_test(NAME stage273_assembly_disassembly_and_architecture_tests COMMAND stage273_assembly_disassembly_and_architecture_tests)

add_executable(stage273_execution_trace_continuation_and_stacks_tests
    tests/unit/stage273_execution_trace_continuation_and_stacks_tests.cpp
)
target_include_directories(stage273_execution_trace_continuation_and_stacks_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage273_execution_trace_continuation_and_stacks_tests PRIVATE winios_core)
winios_set_warnings(stage273_execution_trace_continuation_and_stacks_tests)
add_test(NAME stage273_execution_trace_continuation_and_stacks_tests COMMAND stage273_execution_trace_continuation_and_stacks_tests)

add_executable(stage273_adversarial_provenance_and_maturity_tests
    tests/unit/stage273_adversarial_provenance_and_maturity_tests.cpp
)
target_include_directories(stage273_adversarial_provenance_and_maturity_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage273_adversarial_provenance_and_maturity_tests PRIVATE winios_core)
winios_set_warnings(stage273_adversarial_provenance_and_maturity_tests)
add_test(NAME stage273_adversarial_provenance_and_maturity_tests COMMAND stage273_adversarial_provenance_and_maturity_tests)

add_executable(stage274_baseline_toolchain_and_dialect_tests
    tests/unit/stage274_baseline_toolchain_and_dialect_tests.cpp
)
target_include_directories(stage274_baseline_toolchain_and_dialect_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage274_baseline_toolchain_and_dialect_tests PRIVATE winios_core)
winios_set_warnings(stage274_baseline_toolchain_and_dialect_tests)
add_test(NAME stage274_baseline_toolchain_and_dialect_tests COMMAND stage274_baseline_toolchain_and_dialect_tests)

add_executable(stage274_preprocessing_assym_and_compilation_tests
    tests/unit/stage274_preprocessing_assym_and_compilation_tests.cpp
)
target_include_directories(stage274_preprocessing_assym_and_compilation_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage274_preprocessing_assym_and_compilation_tests PRIVATE winios_core)
winios_set_warnings(stage274_preprocessing_assym_and_compilation_tests)
add_test(NAME stage274_preprocessing_assym_and_compilation_tests COMMAND stage274_preprocessing_assym_and_compilation_tests)

add_executable(stage274_object_disassembly_and_loading_tests
    tests/unit/stage274_object_disassembly_and_loading_tests.cpp
)
target_include_directories(stage274_object_disassembly_and_loading_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage274_object_disassembly_and_loading_tests PRIVATE winios_core)
winios_set_warnings(stage274_object_disassembly_and_loading_tests)
add_test(NAME stage274_object_disassembly_and_loading_tests COMMAND stage274_object_disassembly_and_loading_tests)

add_executable(stage274_execution_trace_and_continuation_tests
    tests/unit/stage274_execution_trace_and_continuation_tests.cpp
)
target_include_directories(stage274_execution_trace_and_continuation_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage274_execution_trace_and_continuation_tests PRIVATE winios_core)
winios_set_warnings(stage274_execution_trace_and_continuation_tests)
add_test(NAME stage274_execution_trace_and_continuation_tests COMMAND stage274_execution_trace_and_continuation_tests)

add_executable(stage274_adversarial_audit_and_maturity_tests
    tests/unit/stage274_adversarial_audit_and_maturity_tests.cpp
)
target_include_directories(stage274_adversarial_audit_and_maturity_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage274_adversarial_audit_and_maturity_tests PRIVATE winios_core)
winios_set_warnings(stage274_adversarial_audit_and_maturity_tests)
add_test(NAME stage274_adversarial_audit_and_maturity_tests COMMAND stage274_adversarial_audit_and_maturity_tests)

add_executable(stage275_baseline_audit_and_source_identity_tests
    tests/unit/stage275_baseline_audit_and_source_identity_tests.cpp
)
target_include_directories(stage275_baseline_audit_and_source_identity_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage275_baseline_audit_and_source_identity_tests PRIVATE winios_core)
winios_set_warnings(stage275_baseline_audit_and_source_identity_tests)
add_test(NAME stage275_baseline_audit_and_source_identity_tests COMMAND stage275_baseline_audit_and_source_identity_tests)

add_executable(stage275_preprocessing_assym_and_compilation_tests
    tests/unit/stage275_preprocessing_assym_and_compilation_tests.cpp
)
target_include_directories(stage275_preprocessing_assym_and_compilation_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage275_preprocessing_assym_and_compilation_tests PRIVATE winios_core)
winios_set_warnings(stage275_preprocessing_assym_and_compilation_tests)
add_test(NAME stage275_preprocessing_assym_and_compilation_tests COMMAND stage275_preprocessing_assym_and_compilation_tests)

add_executable(stage275_object_disassembly_and_loading_tests
    tests/unit/stage275_object_disassembly_and_loading_tests.cpp
)
target_include_directories(stage275_object_disassembly_and_loading_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage275_object_disassembly_and_loading_tests PRIVATE winios_core)
winios_set_warnings(stage275_object_disassembly_and_loading_tests)
add_test(NAME stage275_object_disassembly_and_loading_tests COMMAND stage275_object_disassembly_and_loading_tests)

add_executable(stage275_execution_trace_and_continuation_tests
    tests/unit/stage275_execution_trace_and_continuation_tests.cpp
)
target_include_directories(stage275_execution_trace_and_continuation_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage275_execution_trace_and_continuation_tests PRIVATE winios_core)
winios_set_warnings(stage275_execution_trace_and_continuation_tests)
add_test(NAME stage275_execution_trace_and_continuation_tests COMMAND stage275_execution_trace_and_continuation_tests)

add_executable(stage275_adversarial_audit_and_maturity_tests
    tests/unit/stage275_adversarial_audit_and_maturity_tests.cpp
)
target_include_directories(stage275_adversarial_audit_and_maturity_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage275_adversarial_audit_and_maturity_tests PRIVATE winios_core)
winios_set_warnings(stage275_adversarial_audit_and_maturity_tests)
add_test(NAME stage275_adversarial_audit_and_maturity_tests COMMAND stage275_adversarial_audit_and_maturity_tests)

add_executable(stage276_baseline_and_source_inventory_tests
    tests/unit/stage276_baseline_and_source_inventory_tests.cpp
)
target_include_directories(stage276_baseline_and_source_inventory_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage276_baseline_and_source_inventory_tests PRIVATE winios_core)
winios_set_warnings(stage276_baseline_and_source_inventory_tests)
add_test(NAME stage276_baseline_and_source_inventory_tests COMMAND stage276_baseline_and_source_inventory_tests)

add_executable(stage276_toolchain_and_abi_verification_tests
    tests/unit/stage276_toolchain_and_abi_verification_tests.cpp
)
target_include_directories(stage276_toolchain_and_abi_verification_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage276_toolchain_and_abi_verification_tests PRIVATE winios_core)
winios_set_warnings(stage276_toolchain_and_abi_verification_tests)
add_test(NAME stage276_toolchain_and_abi_verification_tests COMMAND stage276_toolchain_and_abi_verification_tests)

add_executable(stage276_transformed_build_and_object_tests
    tests/unit/stage276_transformed_build_and_object_tests.cpp
)
target_include_directories(stage276_transformed_build_and_object_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage276_transformed_build_and_object_tests PRIVATE winios_core)
winios_set_warnings(stage276_transformed_build_and_object_tests)
add_test(NAME stage276_transformed_build_and_object_tests COMMAND stage276_transformed_build_and_object_tests)

add_executable(stage276_linking_and_execution_trace_tests
    tests/unit/stage276_linking_and_execution_trace_tests.cpp
)
target_include_directories(stage276_linking_and_execution_trace_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage276_linking_and_execution_trace_tests PRIVATE winios_core)
winios_set_warnings(stage276_linking_and_execution_trace_tests)
add_test(NAME stage276_linking_and_execution_trace_tests COMMAND stage276_linking_and_execution_trace_tests)

add_executable(stage276_adversarial_and_maturity_tests
    tests/unit/stage276_adversarial_and_maturity_tests.cpp
)
target_include_directories(stage276_adversarial_and_maturity_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage276_adversarial_and_maturity_tests PRIVATE winios_core)
winios_set_warnings(stage276_adversarial_and_maturity_tests)
add_test(NAME stage276_adversarial_and_maturity_tests COMMAND stage276_adversarial_and_maturity_tests)

add_executable(stage277_baseline_and_hash_investigation_tests
    tests/unit/stage277_baseline_and_hash_investigation_tests.cpp
)
target_include_directories(stage277_baseline_and_hash_investigation_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage277_baseline_and_hash_investigation_tests PRIVATE winios_core)
winios_set_warnings(stage277_baseline_and_hash_investigation_tests)
add_test(NAME stage277_baseline_and_hash_investigation_tests COMMAND stage277_baseline_and_hash_investigation_tests)

add_executable(stage277_artifact_separation_and_toolchain_tests
    tests/unit/stage277_artifact_separation_and_toolchain_tests.cpp
)
target_include_directories(stage277_artifact_separation_and_toolchain_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage277_artifact_separation_and_toolchain_tests PRIVATE winios_core)
winios_set_warnings(stage277_artifact_separation_and_toolchain_tests)
add_test(NAME stage277_artifact_separation_and_toolchain_tests COMMAND stage277_artifact_separation_and_toolchain_tests)

add_executable(stage277_compilation_and_object_inspection_tests
    tests/unit/stage277_compilation_and_object_inspection_tests.cpp
)
target_include_directories(stage277_compilation_and_object_inspection_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage277_compilation_and_object_inspection_tests PRIVATE winios_core)
winios_set_warnings(stage277_compilation_and_object_inspection_tests)
add_test(NAME stage277_compilation_and_object_inspection_tests COMMAND stage277_compilation_and_object_inspection_tests)

add_executable(stage277_guest_execution_and_continuation_tests
    tests/unit/stage277_guest_execution_and_continuation_tests.cpp
)
target_include_directories(stage277_guest_execution_and_continuation_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage277_guest_execution_and_continuation_tests PRIVATE winios_core)
winios_set_warnings(stage277_guest_execution_and_continuation_tests)
add_test(NAME stage277_guest_execution_and_continuation_tests COMMAND stage277_guest_execution_and_continuation_tests)

add_executable(stage277_historical_boot_and_adversarial_tests
    tests/unit/stage277_historical_boot_and_adversarial_tests.cpp
)
target_include_directories(stage277_historical_boot_and_adversarial_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage277_historical_boot_and_adversarial_tests PRIVATE winios_core)
winios_set_warnings(stage277_historical_boot_and_adversarial_tests)
add_test(NAME stage277_historical_boot_and_adversarial_tests COMMAND stage277_historical_boot_and_adversarial_tests)

add_executable(stage278_baseline_and_protected_hash_tests
    tests/unit/stage278_baseline_and_protected_hash_tests.cpp
)
target_include_directories(stage278_baseline_and_protected_hash_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage278_baseline_and_protected_hash_tests PRIVATE winios_core)
winios_set_warnings(stage278_baseline_and_protected_hash_tests)
add_test(NAME stage278_baseline_and_protected_hash_tests COMMAND stage278_baseline_and_protected_hash_tests)

add_executable(stage278_artifact_identity_and_taxonomy_tests
    tests/unit/stage278_artifact_identity_and_taxonomy_tests.cpp
)
target_include_directories(stage278_artifact_identity_and_taxonomy_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage278_artifact_identity_and_taxonomy_tests PRIVATE winios_core)
winios_set_warnings(stage278_artifact_identity_and_taxonomy_tests)
add_test(NAME stage278_artifact_identity_and_taxonomy_tests COMMAND stage278_artifact_identity_and_taxonomy_tests)

add_executable(stage278_toolchain_and_abi_reconciliation_tests
    tests/unit/stage278_toolchain_and_abi_reconciliation_tests.cpp
)
target_include_directories(stage278_toolchain_and_abi_reconciliation_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage278_toolchain_and_abi_reconciliation_tests PRIVATE winios_core)
winios_set_warnings(stage278_toolchain_and_abi_reconciliation_tests)
add_test(NAME stage278_toolchain_and_abi_reconciliation_tests COMMAND stage278_toolchain_and_abi_reconciliation_tests)

add_executable(stage278_adaptation_and_continuation_tests
    tests/unit/stage278_adaptation_and_continuation_tests.cpp
)
target_include_directories(stage278_adaptation_and_continuation_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage278_adaptation_and_continuation_tests PRIVATE winios_core)
winios_set_warnings(stage278_adaptation_and_continuation_tests)
add_test(NAME stage278_adaptation_and_continuation_tests COMMAND stage278_adaptation_and_continuation_tests)

add_executable(stage278_adversarial_and_integrity_tests
    tests/unit/stage278_adversarial_and_integrity_tests.cpp
)
target_include_directories(stage278_adversarial_and_integrity_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage278_adversarial_and_integrity_tests PRIVATE winios_core)
winios_set_warnings(stage278_adversarial_and_integrity_tests)
add_test(NAME stage278_adversarial_and_integrity_tests COMMAND stage278_adversarial_and_integrity_tests)

add_executable(stage279_baseline_and_artifact_audit_tests
    tests/unit/stage279_baseline_and_artifact_audit_tests.cpp
)
target_include_directories(stage279_baseline_and_artifact_audit_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage279_baseline_and_artifact_audit_tests PRIVATE winios_core)
winios_set_warnings(stage279_baseline_and_artifact_audit_tests)
add_test(NAME stage279_baseline_and_artifact_audit_tests COMMAND stage279_baseline_and_artifact_audit_tests)

add_executable(stage279_toolchain_and_darwin_feasibility_tests
    tests/unit/stage279_toolchain_and_darwin_feasibility_tests.cpp
)
target_include_directories(stage279_toolchain_and_darwin_feasibility_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage279_toolchain_and_darwin_feasibility_tests PRIVATE winios_core)
winios_set_warnings(stage279_toolchain_and_darwin_feasibility_tests)
add_test(NAME stage279_toolchain_and_darwin_feasibility_tests COMMAND stage279_toolchain_and_darwin_feasibility_tests)

add_executable(stage279_macho_object_and_relocation_tests
    tests/unit/stage279_macho_object_and_relocation_tests.cpp
)
target_include_directories(stage279_macho_object_and_relocation_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage279_macho_object_and_relocation_tests PRIVATE winios_core)
winios_set_warnings(stage279_macho_object_and_relocation_tests)
add_test(NAME stage279_macho_object_and_relocation_tests COMMAND stage279_macho_object_and_relocation_tests)

add_executable(stage279_adaptation_and_continuation_tests
    tests/unit/stage279_adaptation_and_continuation_tests.cpp
)
target_include_directories(stage279_adaptation_and_continuation_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage279_adaptation_and_continuation_tests PRIVATE winios_core)
winios_set_warnings(stage279_adaptation_and_continuation_tests)
add_test(NAME stage279_adaptation_and_continuation_tests COMMAND stage279_adaptation_and_continuation_tests)

add_executable(stage279_adversarial_and_integrity_tests
    tests/unit/stage279_adversarial_and_integrity_tests.cpp
)
target_include_directories(stage279_adversarial_and_integrity_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage279_adversarial_and_integrity_tests PRIVATE winios_core)
winios_set_warnings(stage279_adversarial_and_integrity_tests)
add_test(NAME stage279_adversarial_and_integrity_tests COMMAND stage279_adversarial_and_integrity_tests)

# Campaign 280 Verification Suites
add_executable(stage280_baseline_and_source_audit_tests
    tests/unit/stage280_baseline_and_source_audit_tests.cpp
)
target_include_directories(stage280_baseline_and_source_audit_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage280_baseline_and_source_audit_tests PRIVATE winios_core)
winios_set_warnings(stage280_baseline_and_source_audit_tests)
add_test(NAME stage280_baseline_and_source_audit_tests COMMAND stage280_baseline_and_source_audit_tests)

add_executable(stage280_toolchain_genassym_and_abi_tests
    tests/unit/stage280_toolchain_genassym_and_abi_tests.cpp
)
target_include_directories(stage280_toolchain_genassym_and_abi_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage280_toolchain_genassym_and_abi_tests PRIVATE winios_core)
winios_set_warnings(stage280_toolchain_genassym_and_abi_tests)
add_test(NAME stage280_toolchain_genassym_and_abi_tests COMMAND stage280_toolchain_genassym_and_abi_tests)

add_executable(stage280_upstream_cswitch_macho_and_reloc_tests
    tests/unit/stage280_upstream_cswitch_macho_and_reloc_tests.cpp
)
target_include_directories(stage280_upstream_cswitch_macho_and_reloc_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage280_upstream_cswitch_macho_and_reloc_tests PRIVATE winios_core)
winios_set_warnings(stage280_upstream_cswitch_macho_and_reloc_tests)
add_test(NAME stage280_upstream_cswitch_macho_and_reloc_tests COMMAND stage280_upstream_cswitch_macho_and_reloc_tests)

add_executable(stage280_reconciliation_loader_and_exec_tests
    tests/unit/stage280_reconciliation_loader_and_exec_tests.cpp
)
target_include_directories(stage280_reconciliation_loader_and_exec_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage280_reconciliation_loader_and_exec_tests PRIVATE winios_core)
winios_set_warnings(stage280_reconciliation_loader_and_exec_tests)
add_test(NAME stage280_reconciliation_loader_and_exec_tests COMMAND stage280_reconciliation_loader_and_exec_tests)

add_executable(stage280_adversarial_provenance_tests
    tests/unit/stage280_adversarial_provenance_tests.cpp
)
target_include_directories(stage280_adversarial_provenance_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage280_adversarial_provenance_tests PRIVATE winios_core)
winios_set_warnings(stage280_adversarial_provenance_tests)
add_test(NAME stage280_adversarial_provenance_tests COMMAND stage280_adversarial_provenance_tests)

# Campaign 281 Verification Suites
add_executable(stage281_timer_and_ssbs_tests
    tests/unit/stage281_timer_and_ssbs_tests.cpp
)
target_include_directories(stage281_timer_and_ssbs_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage281_timer_and_ssbs_tests PRIVATE winios_core)
winios_set_warnings(stage281_timer_and_ssbs_tests)
add_test(NAME stage281_timer_and_ssbs_tests COMMAND stage281_timer_and_ssbs_tests)

add_executable(stage281_macho_object_reloc_and_linker_tests
    tests/unit/stage281_macho_object_reloc_and_linker_tests.cpp
)
target_include_directories(stage281_macho_object_reloc_and_linker_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage281_macho_object_reloc_and_linker_tests PRIVATE winios_core)
winios_set_warnings(stage281_macho_object_reloc_and_linker_tests)
add_test(NAME stage281_macho_object_reloc_and_linker_tests COMMAND stage281_macho_object_reloc_and_linker_tests)

add_executable(stage281_xnu_cswitch_execution_tests
    tests/unit/stage281_xnu_cswitch_execution_tests.cpp
)
target_include_directories(stage281_xnu_cswitch_execution_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage281_xnu_cswitch_execution_tests PRIVATE winios_core)
winios_set_warnings(stage281_xnu_cswitch_execution_tests)
add_test(NAME stage281_xnu_cswitch_execution_tests COMMAND stage281_xnu_cswitch_execution_tests)

add_executable(stage281_adversarial_verification_tests
    tests/unit/stage281_adversarial_verification_tests.cpp
)
target_include_directories(stage281_adversarial_verification_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage281_adversarial_verification_tests PRIVATE winios_core)
winios_set_warnings(stage281_adversarial_verification_tests)
add_test(NAME stage281_adversarial_verification_tests COMMAND stage281_adversarial_verification_tests)

# Campaign 282 Verification Suites
add_executable(stage282_baseline_ssbs_and_pac_core_tests
    tests/unit/stage282_baseline_ssbs_and_pac_core_tests.cpp
)
target_include_directories(stage282_baseline_ssbs_and_pac_core_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage282_baseline_ssbs_and_pac_core_tests PRIVATE winios_core)
winios_set_warnings(stage282_baseline_ssbs_and_pac_core_tests)
add_test(NAME stage282_baseline_ssbs_and_pac_core_tests COMMAND stage282_baseline_ssbs_and_pac_core_tests)

add_executable(stage282_xnu_deps_and_multi_object_linker_tests
    tests/unit/stage282_xnu_deps_and_multi_object_linker_tests.cpp
)
target_include_directories(stage282_xnu_deps_and_multi_object_linker_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage282_xnu_deps_and_multi_object_linker_tests PRIVATE winios_core)
winios_set_warnings(stage282_xnu_deps_and_multi_object_linker_tests)
add_test(NAME stage282_xnu_deps_and_multi_object_linker_tests COMMAND stage282_xnu_deps_and_multi_object_linker_tests)

add_executable(stage282_upstream_pac_execution_tests
    tests/unit/stage282_upstream_pac_execution_tests.cpp
)
target_include_directories(stage282_upstream_pac_execution_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage282_upstream_pac_execution_tests PRIVATE winios_core)
winios_set_warnings(stage282_upstream_pac_execution_tests)
add_test(NAME stage282_upstream_pac_execution_tests COMMAND stage282_upstream_pac_execution_tests)

add_executable(stage282_adversarial_verification_tests
    tests/unit/stage282_adversarial_verification_tests.cpp
)
target_include_directories(stage282_adversarial_verification_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage282_adversarial_verification_tests PRIVATE winios_core)
winios_set_warnings(stage282_adversarial_verification_tests)
add_test(NAME stage282_adversarial_verification_tests COMMAND stage282_adversarial_verification_tests)

add_executable(stage283_macho_reloc_and_closure_tests
    tests/unit/stage283_macho_reloc_and_closure_tests.cpp
)
target_include_directories(stage283_macho_reloc_and_closure_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage283_macho_reloc_and_closure_tests PRIVATE winios_core)
winios_set_warnings(stage283_macho_reloc_and_closure_tests)
add_test(NAME stage283_macho_reloc_and_closure_tests COMMAND stage283_macho_reloc_and_closure_tests)

add_executable(stage284_xnu_typed_allocator_and_ro_tests
    tests/unit/stage284_xnu_typed_allocator_and_ro_tests.cpp
)
target_include_directories(stage284_xnu_typed_allocator_and_ro_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage284_xnu_typed_allocator_and_ro_tests PRIVATE winios_core)
winios_set_warnings(stage284_xnu_typed_allocator_and_ro_tests)
add_test(NAME stage284_xnu_typed_allocator_and_ro_tests COMMAND stage284_xnu_typed_allocator_and_ro_tests)

add_executable(stage284_thread_task_closure_tests
    tests/unit/stage284_thread_task_closure_tests.cpp
)
target_include_directories(stage284_thread_task_closure_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage284_thread_task_closure_tests PRIVATE winios_core)
winios_set_warnings(stage284_thread_task_closure_tests)
add_test(NAME stage284_thread_task_closure_tests COMMAND stage284_thread_task_closure_tests)

add_executable(stage284_genuine_continuation_and_scheduler_tests
    tests/unit/stage284_genuine_continuation_and_scheduler_tests.cpp
)
target_include_directories(stage284_genuine_continuation_and_scheduler_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage284_genuine_continuation_and_scheduler_tests PRIVATE winios_core)
winios_set_warnings(stage284_genuine_continuation_and_scheduler_tests)
add_test(NAME stage284_genuine_continuation_and_scheduler_tests COMMAND stage284_genuine_continuation_and_scheduler_tests)

add_executable(stage284_arm64e_pac_exception_conformance_tests
    tests/unit/stage284_arm64e_pac_exception_conformance_tests.cpp
)
target_include_directories(stage284_arm64e_pac_exception_conformance_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage284_arm64e_pac_exception_conformance_tests PRIVATE winios_core)
winios_set_warnings(stage284_arm64e_pac_exception_conformance_tests)
add_test(NAME stage284_arm64e_pac_exception_conformance_tests COMMAND stage284_arm64e_pac_exception_conformance_tests)

add_executable(stage284_macho_linker_audit_tests
    tests/unit/stage284_macho_linker_audit_tests.cpp
)
target_include_directories(stage284_macho_linker_audit_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage284_macho_linker_audit_tests PRIVATE winios_core)
winios_set_warnings(stage284_macho_linker_audit_tests)
add_test(NAME stage284_macho_linker_audit_tests COMMAND stage284_macho_linker_audit_tests)

add_executable(stage285_genuine_thread_lifecycle_tests
    tests/unit/stage285_genuine_thread_lifecycle_tests.cpp
)
target_include_directories(stage285_genuine_thread_lifecycle_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage285_genuine_thread_lifecycle_tests PRIVATE winios_core)
winios_set_warnings(stage285_genuine_thread_lifecycle_tests)
add_test(NAME stage285_genuine_thread_lifecycle_tests COMMAND stage285_genuine_thread_lifecycle_tests)

add_executable(stage285_genuine_scheduler_lock_sync_tests
    tests/unit/stage285_genuine_scheduler_lock_sync_tests.cpp
)
target_include_directories(stage285_genuine_scheduler_lock_sync_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage285_genuine_scheduler_lock_sync_tests PRIVATE winios_core)
winios_set_warnings(stage285_genuine_scheduler_lock_sync_tests)
add_test(NAME stage285_genuine_scheduler_lock_sync_tests COMMAND stage285_genuine_scheduler_lock_sync_tests)

add_executable(stage285_smp_arm64e_scheduler_conformance_tests
    tests/unit/stage285_smp_arm64e_scheduler_conformance_tests.cpp
)
target_include_directories(stage285_smp_arm64e_scheduler_conformance_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage285_smp_arm64e_scheduler_conformance_tests PRIVATE winios_core)
winios_set_warnings(stage285_smp_arm64e_scheduler_conformance_tests)
add_test(NAME stage285_smp_arm64e_scheduler_conformance_tests COMMAND stage285_smp_arm64e_scheduler_conformance_tests)

add_executable(stage285_macho_linker_security_audit_tests
    tests/unit/stage285_macho_linker_security_audit_tests.cpp
)
target_include_directories(stage285_macho_linker_security_audit_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage285_macho_linker_security_audit_tests PRIVATE winios_core)
winios_set_warnings(stage285_macho_linker_security_audit_tests)
add_test(NAME stage285_macho_linker_security_audit_tests COMMAND stage285_macho_linker_security_audit_tests)

add_executable(stage286_genuine_waitq_runq_lifecycle_tests
    tests/unit/stage286_genuine_waitq_runq_lifecycle_tests.cpp
)
target_include_directories(stage286_genuine_waitq_runq_lifecycle_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage286_genuine_waitq_runq_lifecycle_tests PRIVATE winios_core)
winios_set_warnings(stage286_genuine_waitq_runq_lifecycle_tests)
add_test(NAME stage286_genuine_waitq_runq_lifecycle_tests COMMAND stage286_genuine_waitq_runq_lifecycle_tests)

add_executable(stage286_smp_waitq_runq_adversarial_tests
    tests/unit/stage286_smp_waitq_runq_adversarial_tests.cpp
)
target_include_directories(stage286_smp_waitq_runq_adversarial_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage286_smp_waitq_runq_adversarial_tests PRIVATE winios_core)
winios_set_warnings(stage286_smp_waitq_runq_adversarial_tests)
add_test(NAME stage286_smp_waitq_runq_adversarial_tests COMMAND stage286_smp_waitq_runq_adversarial_tests)

add_executable(stage287_genuine_termination_and_teardown_tests
    tests/unit/stage287_genuine_termination_and_teardown_tests.cpp
)
target_include_directories(stage287_genuine_termination_and_teardown_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage287_genuine_termination_and_teardown_tests PRIVATE winios_core)
winios_set_warnings(stage287_genuine_termination_and_teardown_tests)
add_test(NAME stage287_genuine_termination_and_teardown_tests COMMAND stage287_genuine_termination_and_teardown_tests)

add_executable(stage287_genuine_ipi_ast_remote_sched_tests
    tests/unit/stage287_genuine_ipi_ast_remote_sched_tests.cpp
)
target_include_directories(stage287_genuine_ipi_ast_remote_sched_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage287_genuine_ipi_ast_remote_sched_tests PRIVATE winios_core)
winios_set_warnings(stage287_genuine_ipi_ast_remote_sched_tests)
add_test(NAME stage287_genuine_ipi_ast_remote_sched_tests COMMAND stage287_genuine_ipi_ast_remote_sched_tests)

add_executable(stage287_smp_replay_adversarial_tests
    tests/unit/stage287_smp_replay_adversarial_tests.cpp
)
target_include_directories(stage287_smp_replay_adversarial_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage287_smp_replay_adversarial_tests PRIVATE winios_core)
winios_set_warnings(stage287_smp_replay_adversarial_tests)
add_test(NAME stage287_smp_replay_adversarial_tests COMMAND stage287_smp_replay_adversarial_tests)

add_executable(stage288_proc_sched_timer_clock_tests
    tests/unit/stage288_proc_sched_timer_clock_tests.cpp
)
target_include_directories(stage288_proc_sched_timer_clock_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage288_proc_sched_timer_clock_tests PRIVATE winios_core)
winios_set_warnings(stage288_proc_sched_timer_clock_tests)
add_test(NAME stage288_proc_sched_timer_clock_tests COMMAND stage288_proc_sched_timer_clock_tests)

add_executable(stage288_ipc_vm_pmap_bootstrap_tests
    tests/unit/stage288_ipc_vm_pmap_bootstrap_tests.cpp
)
target_include_directories(stage288_ipc_vm_pmap_bootstrap_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage288_ipc_vm_pmap_bootstrap_tests PRIVATE winios_core)
winios_set_warnings(stage288_ipc_vm_pmap_bootstrap_tests)
add_test(NAME stage288_ipc_vm_pmap_bootstrap_tests COMMAND stage288_ipc_vm_pmap_bootstrap_tests)

add_executable(stage288_smp_replay_adversarial_tests
    tests/unit/stage288_smp_replay_adversarial_tests.cpp
)
target_include_directories(stage288_smp_replay_adversarial_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage288_smp_replay_adversarial_tests PRIVATE winios_core)
winios_set_warnings(stage288_smp_replay_adversarial_tests)
add_test(NAME stage288_smp_replay_adversarial_tests COMMAND stage288_smp_replay_adversarial_tests)

add_executable(stage289_physmem_page_pmap_tests
    tests/unit/stage289_physmem_page_pmap_tests.cpp
)
target_include_directories(stage289_physmem_page_pmap_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage289_physmem_page_pmap_tests PRIVATE winios_core)
winios_set_warnings(stage289_physmem_page_pmap_tests)
add_test(NAME stage289_physmem_page_pmap_tests COMMAND stage289_physmem_page_pmap_tests)

add_executable(stage289_vm_map_submap_bootstrap_tests
    tests/unit/stage289_vm_map_submap_bootstrap_tests.cpp
)
target_include_directories(stage289_vm_map_submap_bootstrap_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage289_vm_map_submap_bootstrap_tests PRIVATE winios_core)
winios_set_warnings(stage289_vm_map_submap_bootstrap_tests)
add_test(NAME stage289_vm_map_submap_bootstrap_tests COMMAND stage289_vm_map_submap_bootstrap_tests)

add_executable(stage289_smp_init_adversarial_tests
    tests/unit/stage289_smp_init_adversarial_tests.cpp
)
target_include_directories(stage289_smp_init_adversarial_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage289_smp_init_adversarial_tests PRIVATE winios_core)
winios_set_warnings(stage289_smp_init_adversarial_tests)
add_test(NAME stage289_smp_init_adversarial_tests COMMAND stage289_smp_init_adversarial_tests)

add_executable(stage290_physmem_reconcile_tests
    tests/unit/stage290_physmem_reconcile_tests.cpp
)
target_include_directories(stage290_physmem_reconcile_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage290_physmem_reconcile_tests PRIVATE winios_core)
winios_set_warnings(stage290_physmem_reconcile_tests)
add_test(NAME stage290_physmem_reconcile_tests COMMAND stage290_physmem_reconcile_tests)

add_executable(stage290_pmap_translation_tlb_tests
    tests/unit/stage290_pmap_translation_tlb_tests.cpp
)
target_include_directories(stage290_pmap_translation_tlb_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage290_pmap_translation_tlb_tests PRIVATE winios_core)
winios_set_warnings(stage290_pmap_translation_tlb_tests)
add_test(NAME stage290_pmap_translation_tlb_tests COMMAND stage290_pmap_translation_tlb_tests)

add_executable(stage290_pac_linkerset_bootstrap_tests
    tests/unit/stage290_pac_linkerset_bootstrap_tests.cpp
)
target_include_directories(stage290_pac_linkerset_bootstrap_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage290_pac_linkerset_bootstrap_tests PRIVATE winios_core)
winios_set_warnings(stage290_pac_linkerset_bootstrap_tests)
add_test(NAME stage290_pac_linkerset_bootstrap_tests COMMAND stage290_pac_linkerset_bootstrap_tests)

add_executable(stage291_mac_policy_init_tests
    tests/unit/stage291_mac_policy_init_tests.cpp
)
target_include_directories(stage291_mac_policy_init_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage291_mac_policy_init_tests PRIVATE winios_core)
winios_set_warnings(stage291_mac_policy_init_tests)
add_test(NAME stage291_mac_policy_init_tests COMMAND stage291_mac_policy_init_tests)

add_executable(stage291_compat_linkerset_pac_tests
    tests/unit/stage291_compat_linkerset_pac_tests.cpp
)
target_include_directories(stage291_compat_linkerset_pac_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage291_compat_linkerset_pac_tests PRIVATE winios_core)
winios_set_warnings(stage291_compat_linkerset_pac_tests)
add_test(NAME stage291_compat_linkerset_pac_tests COMMAND stage291_compat_linkerset_pac_tests)

add_executable(stage291_bootstrap_continuation_replay_tests
    tests/unit/stage291_bootstrap_continuation_replay_tests.cpp
)
target_include_directories(stage291_bootstrap_continuation_replay_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage291_bootstrap_continuation_replay_tests PRIVATE winios_core)
winios_set_warnings(stage291_bootstrap_continuation_replay_tests)
add_test(NAME stage291_bootstrap_continuation_replay_tests COMMAND stage291_bootstrap_continuation_replay_tests)

add_executable(stage292_ttbr1_translation_tests
    tests/unit/stage292_ttbr1_translation_tests.cpp
)
target_include_directories(stage292_ttbr1_translation_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage292_ttbr1_translation_tests PRIVATE winios_core)
winios_set_warnings(stage292_ttbr1_translation_tests)
add_test(NAME stage292_ttbr1_translation_tests COMMAND stage292_ttbr1_translation_tests)

add_executable(stage292_vm_metadata_tests
    tests/unit/stage292_vm_metadata_tests.cpp
)
target_include_directories(stage292_vm_metadata_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage292_vm_metadata_tests PRIVATE winios_core)
winios_set_warnings(stage292_vm_metadata_tests)
add_test(NAME stage292_vm_metadata_tests COMMAND stage292_vm_metadata_tests)

add_executable(stage292_ipc_bootstrap_and_integrity_tests
    tests/unit/stage292_ipc_bootstrap_and_integrity_tests.cpp
)
target_include_directories(stage292_ipc_bootstrap_and_integrity_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage292_ipc_bootstrap_and_integrity_tests PRIVATE winios_core)
winios_set_warnings(stage292_ipc_bootstrap_and_integrity_tests)
add_test(NAME stage292_ipc_bootstrap_and_integrity_tests COMMAND stage292_ipc_bootstrap_and_integrity_tests)

add_executable(stage293_zone_and_continuous_bootstrap_tests
    tests/unit/stage293_zone_and_continuous_bootstrap_tests.cpp
)
target_include_directories(stage293_zone_and_continuous_bootstrap_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage293_zone_and_continuous_bootstrap_tests PRIVATE winios_core)
winios_set_warnings(stage293_zone_and_continuous_bootstrap_tests)
add_test(NAME stage293_zone_and_continuous_bootstrap_tests COMMAND stage293_zone_and_continuous_bootstrap_tests)

add_executable(stage293_zone_semantics_and_ipc_tests
    tests/unit/stage293_zone_semantics_and_ipc_tests.cpp
)
target_include_directories(stage293_zone_semantics_and_ipc_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage293_zone_semantics_and_ipc_tests PRIVATE winios_core)
winios_set_warnings(stage293_zone_semantics_and_ipc_tests)
add_test(NAME stage293_zone_semantics_and_ipc_tests COMMAND stage293_zone_semantics_and_ipc_tests)

add_executable(stage294_vm_object_and_continuous_bootstrap_tests
    tests/unit/stage294_vm_object_and_continuous_bootstrap_tests.cpp
)
target_include_directories(stage294_vm_object_and_continuous_bootstrap_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage294_vm_object_and_continuous_bootstrap_tests PRIVATE winios_core)
winios_set_warnings(stage294_vm_object_and_continuous_bootstrap_tests)
add_test(NAME stage294_vm_object_and_continuous_bootstrap_tests COMMAND stage294_vm_object_and_continuous_bootstrap_tests)

add_executable(stage294_vm_page_queue_and_smr_tests
    tests/unit/stage294_vm_page_queue_and_smr_tests.cpp
)
target_include_directories(stage294_vm_page_queue_and_smr_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage294_vm_page_queue_and_smr_tests PRIVATE winios_core)
winios_set_warnings(stage294_vm_page_queue_and_smr_tests)
add_test(NAME stage294_vm_page_queue_and_smr_tests COMMAND stage294_vm_page_queue_and_smr_tests)

add_executable(stage295_machine_clock_and_continuous_bootstrap_tests
    tests/unit/stage295_machine_clock_and_continuous_bootstrap_tests.cpp
)
target_include_directories(stage295_machine_clock_and_continuous_bootstrap_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage295_machine_clock_and_continuous_bootstrap_tests PRIVATE winios_core)
winios_set_warnings(stage295_machine_clock_and_continuous_bootstrap_tests)
add_test(NAME stage295_machine_clock_and_continuous_bootstrap_tests COMMAND stage295_machine_clock_and_continuous_bootstrap_tests)

add_executable(stage295_timer_gic_sysctl_and_smp_tests
    tests/unit/stage295_timer_gic_sysctl_and_smp_tests.cpp
)
target_include_directories(stage295_timer_gic_sysctl_and_smp_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage295_timer_gic_sysctl_and_smp_tests PRIVATE winios_core)
winios_set_warnings(stage295_timer_gic_sysctl_and_smp_tests)
add_test(NAME stage295_timer_gic_sysctl_and_smp_tests COMMAND stage295_timer_gic_sysctl_and_smp_tests)

add_executable(stage296_kmem_crypto_and_continuous_bootstrap_tests
    tests/unit/stage296_kmem_crypto_and_continuous_bootstrap_tests.cpp
)
target_include_directories(stage296_kmem_crypto_and_continuous_bootstrap_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage296_kmem_crypto_and_continuous_bootstrap_tests PRIVATE winios_core)
winios_set_warnings(stage296_kmem_crypto_and_continuous_bootstrap_tests)
add_test(NAME stage296_kmem_crypto_and_continuous_bootstrap_tests COMMAND stage296_kmem_crypto_and_continuous_bootstrap_tests)

add_executable(stage296_pmap_protection_and_smp_tests
    tests/unit/stage296_pmap_protection_and_smp_tests.cpp
)
target_include_directories(stage296_pmap_protection_and_smp_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage296_pmap_protection_and_smp_tests PRIVATE winios_core)
winios_set_warnings(stage296_pmap_protection_and_smp_tests)
add_test(NAME stage296_pmap_protection_and_smp_tests COMMAND stage296_pmap_protection_and_smp_tests)

add_executable(stage297_lockdown_and_continuous_bootstrap_tests
    tests/unit/stage297_lockdown_and_continuous_bootstrap_tests.cpp
)
target_include_directories(stage297_lockdown_and_continuous_bootstrap_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage297_lockdown_and_continuous_bootstrap_tests PRIVATE winios_core)
winios_set_warnings(stage297_lockdown_and_continuous_bootstrap_tests)
add_test(NAME stage297_lockdown_and_continuous_bootstrap_tests COMMAND stage297_lockdown_and_continuous_bootstrap_tests)

add_executable(stage297_pac_pmap_and_smp_security_tests
    tests/unit/stage297_pac_pmap_and_smp_security_tests.cpp
)
target_include_directories(stage297_pac_pmap_and_smp_security_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage297_pac_pmap_and_smp_security_tests PRIVATE winios_core)
winios_set_warnings(stage297_pac_pmap_and_smp_security_tests)
add_test(NAME stage297_pac_pmap_and_smp_security_tests COMMAND stage297_pac_pmap_and_smp_security_tests)

add_executable(stage298_bsd_init_and_continuous_bootstrap_tests
    tests/unit/stage298_bsd_init_and_continuous_bootstrap_tests.cpp
)
target_include_directories(stage298_bsd_init_and_continuous_bootstrap_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage298_bsd_init_and_continuous_bootstrap_tests PRIVATE winios_core)
winios_set_warnings(stage298_bsd_init_and_continuous_bootstrap_tests)
add_test(NAME stage298_bsd_init_and_continuous_bootstrap_tests COMMAND stage298_bsd_init_and_continuous_bootstrap_tests)

add_executable(stage298_proc_vfs_and_security_tests
    tests/unit/stage298_proc_vfs_and_security_tests.cpp
)
target_include_directories(stage298_proc_vfs_and_security_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage298_proc_vfs_and_security_tests PRIVATE winios_core)
winios_set_warnings(stage298_proc_vfs_and_security_tests)
add_test(NAME stage298_proc_vfs_and_security_tests COMMAND stage298_proc_vfs_and_security_tests)

add_executable(stage299_kmem_alloc_and_physmem_tests
    tests/unit/stage299_kmem_alloc_and_physmem_tests.cpp
)
target_include_directories(stage299_kmem_alloc_and_physmem_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage299_kmem_alloc_and_physmem_tests PRIVATE winios_core)
winios_set_warnings(stage299_kmem_alloc_and_physmem_tests)
add_test(NAME stage299_kmem_alloc_and_physmem_tests COMMAND stage299_kmem_alloc_and_physmem_tests)

add_executable(stage299_bsd_continuation_and_security_tests
    tests/unit/stage299_bsd_continuation_and_security_tests.cpp
)
target_include_directories(stage299_bsd_continuation_and_security_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage299_bsd_continuation_and_security_tests PRIVATE winios_core)
winios_set_warnings(stage299_bsd_continuation_and_security_tests)
add_test(NAME stage299_bsd_continuation_and_security_tests COMMAND stage299_bsd_continuation_and_security_tests)

add_executable(stage300_vm_map_and_kmem_range_tests
    tests/unit/stage300_vm_map_and_kmem_range_tests.cpp
)
target_include_directories(stage300_vm_map_and_kmem_range_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage300_vm_map_and_kmem_range_tests PRIVATE winios_core)
winios_set_warnings(stage300_vm_map_and_kmem_range_tests)
add_test(NAME stage300_vm_map_and_kmem_range_tests COMMAND stage300_vm_map_and_kmem_range_tests)

add_executable(stage300_continuous_bsd_and_security_tests
    tests/unit/stage300_continuous_bsd_and_security_tests.cpp
)
target_include_directories(stage300_continuous_bsd_and_security_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage300_continuous_bsd_and_security_tests PRIVATE winios_core)
winios_set_warnings(stage300_continuous_bsd_and_security_tests)
add_test(NAME stage300_continuous_bsd_and_security_tests COMMAND stage300_continuous_bsd_and_security_tests)

add_executable(stage301_vm_init_and_pageable_map_tests
    tests/unit/stage301_vm_init_and_pageable_map_tests.cpp
)
target_include_directories(stage301_vm_init_and_pageable_map_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage301_vm_init_and_pageable_map_tests PRIVATE winios_core)
winios_set_warnings(stage301_vm_init_and_pageable_map_tests)
add_test(NAME stage301_vm_init_and_pageable_map_tests COMMAND stage301_vm_init_and_pageable_map_tests)

add_executable(stage301_continuous_bsd_and_vfs_tests
    tests/unit/stage301_continuous_bsd_and_vfs_tests.cpp
)
target_include_directories(stage301_continuous_bsd_and_vfs_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage301_continuous_bsd_and_vfs_tests PRIVATE winios_core)
winios_set_warnings(stage301_continuous_bsd_and_vfs_tests)
add_test(NAME stage301_continuous_bsd_and_vfs_tests COMMAND stage301_continuous_bsd_and_vfs_tests)

add_executable(stage302_kmem_suballoc_and_pageable_map_tests
    tests/unit/stage302_kmem_suballoc_and_pageable_map_tests.cpp
)
target_include_directories(stage302_kmem_suballoc_and_pageable_map_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage302_kmem_suballoc_and_pageable_map_tests PRIVATE winios_core)
winios_set_warnings(stage302_kmem_suballoc_and_pageable_map_tests)
add_test(NAME stage302_kmem_suballoc_and_pageable_map_tests COMMAND stage302_kmem_suballoc_and_pageable_map_tests)

add_executable(stage302_continuous_bsd_and_vm_tests
    tests/unit/stage302_continuous_bsd_and_vm_tests.cpp
)
target_include_directories(stage302_continuous_bsd_and_vm_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage302_continuous_bsd_and_vm_tests PRIVATE winios_core)
winios_set_warnings(stage302_continuous_bsd_and_vm_tests)
add_test(NAME stage302_continuous_bsd_and_vm_tests COMMAND stage302_continuous_bsd_and_vm_tests)

add_executable(stage303_arm64_abi_and_kmem_suballoc_tests
    tests/unit/stage303_arm64_abi_and_kmem_suballoc_tests.cpp
)
target_include_directories(stage303_arm64_abi_and_kmem_suballoc_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage303_arm64_abi_and_kmem_suballoc_tests PRIVATE winios_core)
winios_set_warnings(stage303_arm64_abi_and_kmem_suballoc_tests)
add_test(NAME stage303_arm64_abi_and_kmem_suballoc_tests COMMAND stage303_arm64_abi_and_kmem_suballoc_tests)

add_executable(stage303_continuous_bsd_and_pageable_map_tests
    tests/unit/stage303_continuous_bsd_and_pageable_map_tests.cpp
)
target_include_directories(stage303_continuous_bsd_and_pageable_map_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage303_continuous_bsd_and_pageable_map_tests PRIVATE winios_core)
winios_set_warnings(stage303_continuous_bsd_and_pageable_map_tests)
add_test(NAME stage303_continuous_bsd_and_pageable_map_tests COMMAND stage303_continuous_bsd_and_pageable_map_tests)

add_executable(stage304_null_map_forensics_and_abi_tests
    tests/unit/stage304_null_map_forensics_and_abi_tests.cpp
)
target_include_directories(stage304_null_map_forensics_and_abi_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage304_null_map_forensics_and_abi_tests PRIVATE winios_core)
winios_set_warnings(stage304_null_map_forensics_and_abi_tests)
add_test(NAME stage304_null_map_forensics_and_abi_tests COMMAND stage304_null_map_forensics_and_abi_tests)

add_executable(stage304_continuous_bsd_and_callsite_tests
    tests/unit/stage304_continuous_bsd_and_callsite_tests.cpp
)
target_include_directories(stage304_continuous_bsd_and_callsite_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage304_continuous_bsd_and_callsite_tests PRIVATE winios_core)
winios_set_warnings(stage304_continuous_bsd_and_callsite_tests)
add_test(NAME stage304_continuous_bsd_and_callsite_tests COMMAND stage304_continuous_bsd_and_callsite_tests)

add_executable(stage305_instruction_level_null_map_tests
    tests/unit/stage305_instruction_level_null_map_tests.cpp
)
target_include_directories(stage305_instruction_level_null_map_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage305_instruction_level_null_map_tests PRIVATE winios_core)
winios_set_warnings(stage305_instruction_level_null_map_tests)
add_test(NAME stage305_instruction_level_null_map_tests COMMAND stage305_instruction_level_null_map_tests)

add_executable(stage305_continuous_bsd_reachability_tests
    tests/unit/stage305_continuous_bsd_reachability_tests.cpp
)
target_include_directories(stage305_continuous_bsd_reachability_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage305_continuous_bsd_reachability_tests PRIVATE winios_core)
winios_set_warnings(stage305_continuous_bsd_reachability_tests)
add_test(NAME stage305_continuous_bsd_reachability_tests COMMAND stage305_continuous_bsd_reachability_tests)

add_executable(stage306_runtime_forensics_and_abi_tests
    tests/unit/stage306_runtime_forensics_and_abi_tests.cpp
)
target_include_directories(stage306_runtime_forensics_and_abi_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage306_runtime_forensics_and_abi_tests PRIVATE winios_core)
winios_set_warnings(stage306_runtime_forensics_and_abi_tests)
add_test(NAME stage306_runtime_forensics_and_abi_tests COMMAND stage306_runtime_forensics_and_abi_tests)

add_executable(stage306_continuous_bsd_and_reachability_tests
    tests/unit/stage306_continuous_bsd_and_reachability_tests.cpp
)
target_include_directories(stage306_continuous_bsd_and_reachability_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage306_continuous_bsd_and_reachability_tests PRIVATE winios_core)
winios_set_warnings(stage306_continuous_bsd_and_reachability_tests)
add_test(NAME stage306_continuous_bsd_and_reachability_tests COMMAND stage306_continuous_bsd_and_reachability_tests)

add_executable(stage308_vm_dependency_and_suballoc_tests
    tests/unit/stage308_vm_dependency_and_suballoc_tests.cpp
)
target_include_directories(stage308_vm_dependency_and_suballoc_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage308_vm_dependency_and_suballoc_tests PRIVATE winios_core)
winios_set_warnings(stage308_vm_dependency_and_suballoc_tests)
add_test(NAME stage308_vm_dependency_and_suballoc_tests COMMAND stage308_vm_dependency_and_suballoc_tests)

add_executable(stage308_continuous_bsd_and_pageable_map_tests
    tests/unit/stage308_continuous_bsd_and_pageable_map_tests.cpp
)
target_include_directories(stage308_continuous_bsd_and_pageable_map_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage308_continuous_bsd_and_pageable_map_tests PRIVATE winios_core)
winios_set_warnings(stage308_continuous_bsd_and_pageable_map_tests)
add_test(NAME stage308_continuous_bsd_and_pageable_map_tests COMMAND stage308_continuous_bsd_and_pageable_map_tests)

add_executable(stage309_instruction_level_forensics_tests
    tests/unit/stage309_instruction_level_forensics_tests.cpp
)
target_include_directories(stage309_instruction_level_forensics_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage309_instruction_level_forensics_tests PRIVATE winios_core)
winios_set_warnings(stage309_instruction_level_forensics_tests)
add_test(NAME stage309_instruction_level_forensics_tests COMMAND stage309_instruction_level_forensics_tests)

add_executable(stage309_continuous_bsd_and_reachability_tests
    tests/unit/stage309_continuous_bsd_and_reachability_tests.cpp
)
target_include_directories(stage309_continuous_bsd_and_reachability_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage309_continuous_bsd_and_reachability_tests PRIVATE winios_core)
winios_set_warnings(stage309_continuous_bsd_and_reachability_tests)
add_test(NAME stage309_continuous_bsd_and_reachability_tests COMMAND stage309_continuous_bsd_and_reachability_tests)

add_executable(stage310_null_map_forensics_and_callsite_tests
    tests/unit/stage310_null_map_forensics_and_callsite_tests.cpp
)
target_include_directories(stage310_null_map_forensics_and_callsite_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage310_null_map_forensics_and_callsite_tests PRIVATE winios_core)
winios_set_warnings(stage310_null_map_forensics_and_callsite_tests)
add_test(NAME stage310_null_map_forensics_and_callsite_tests COMMAND stage310_null_map_forensics_and_callsite_tests)

add_executable(stage310_continuous_bsd_and_reachability_tests
    tests/unit/stage310_continuous_bsd_and_reachability_tests.cpp
)
target_include_directories(stage310_continuous_bsd_and_reachability_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage310_continuous_bsd_and_reachability_tests PRIVATE winios_core)
winios_set_warnings(stage310_continuous_bsd_and_reachability_tests)
add_test(NAME stage310_continuous_bsd_and_reachability_tests COMMAND stage310_continuous_bsd_and_reachability_tests)

add_executable(stage311_instruction_level_null_map_tests
    tests/unit/stage311_instruction_level_null_map_tests.cpp
)
target_include_directories(stage311_instruction_level_null_map_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage311_instruction_level_null_map_tests PRIVATE winios_core)
winios_set_warnings(stage311_instruction_level_null_map_tests)
add_test(NAME stage311_instruction_level_null_map_tests COMMAND stage311_instruction_level_null_map_tests)

add_executable(stage311_continuous_bsd_and_callsite_tests
    tests/unit/stage311_continuous_bsd_and_callsite_tests.cpp
)
target_include_directories(stage311_continuous_bsd_and_callsite_tests PRIVATE . include guest-sdk/include src tests)
target_link_libraries(stage311_continuous_bsd_and_callsite_tests PRIVATE winios_core)
winios_set_warnings(stage311_continuous_bsd_and_callsite_tests)
add_test(NAME stage311_continuous_bsd_and_callsite_tests COMMAND stage311_continuous_bsd_and_callsite_tests)




















































































































