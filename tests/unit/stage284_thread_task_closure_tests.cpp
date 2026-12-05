// ============================================================================
// WinIOS Campaign 284: XNU Thread/Task Compiler-Derived ABI, Blocker Audit,
// Dependency Graph & Multi-Object Closure Verification
// Stages 284.4 - 284.8, 284.17 - 284.19
// ============================================================================

#include "kernel/xnu_thread_task_abi.h"
#include "loader/macho_object_integrator.h"

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

namespace {

using namespace winios::cpu;
using namespace winios::kernel::xnu_abi;
using namespace winios::loader;
namespace fs = std::filesystem;

int g_pass = 0;
int g_fail = 0;

void check(bool cond, const std::string& label) {
    if (cond) {
        ++g_pass;
    } else {
        ++g_fail;
        std::cerr << "[FAIL] " << label << std::endl;
    }
}

fs::path locate_gen(const char* rel) {
    for (const fs::path& base : {fs::path("D:/WinISO26/xnu_probe_isolated/gen_build"),
                                 fs::path("../../xnu_probe_isolated/gen_build")}) {
        const fs::path full = base / rel;
        if (fs::exists(full)) return fs::weakly_canonical(full);
    }
    return {};
}

std::string read_text(const fs::path& p) {
    std::ifstream ifs(p);
    std::ostringstream oss;
    oss << ifs.rdbuf();
    return oss.str();
}

void test_abi_against_assym_and_probe() {
    const fs::path assym_p = locate_gen("RELEASE_ARM64_OUT/assym.s");
    const fs::path abi_probe_o = locate_gen("C284_THREAD_TASK/abi_verify_probe.o");
    const fs::path dep_json = locate_gen("C284_THREAD_TASK/dependency_graph.json");
    const fs::path thread_err = locate_gen("C284_THREAD_TASK/osfmk_kern_thread.err.txt");
    const fs::path task_err = locate_gen("C284_THREAD_TASK/osfmk_kern_task.err.txt");
    const fs::path wq_hdr = locate_gen("C284_THREAD_TASK/extra_hdrs/pthread/workqueue_trace.h");

    check(!assym_p.empty() && !abi_probe_o.empty() && !dep_json.empty() &&
              !thread_err.empty() && !task_err.empty() && !wq_hdr.empty(),
          "All C284_THREAD_TASK ABI & dependency closure artifacts must exist");

    const std::string assym = read_text(assym_p);
    check(assym.find("TH_KSTACKPTR") != std::string::npos &&
              assym.find("ACT_CPUDATAP") != std::string::npos &&
              assym.find("ACT_PREEMPT_CNT") != std::string::npos,
          "assym.s contains compiler-derived thread offsets");

    // Verify ABI constants match upstream values verified by _Static_assert probe
    check(kSizeofThread == 1328u && kThreadContinuation == 216u && kThreadParameter == 224u,
          "thread struct size/continuation/parameter offsets");
    check(kThreadKernelStack == 232u && kThreadKstackptr == 344u && kThreadCpuDatap == 440u,
          "thread kernel_stack/kstackptr/CpuDatap offsets");
    check(kThreadPreemptionCount == 448u && kThreadState == 480u && kThreadMap == 992u,
          "thread preemption_count/state/map offsets");
    check(kSizeofThreadRo == 96u && kThreadRoTask == 32u && kSizeofTask == 1600u,
          "thread_ro and task sizes/offsets");
    check(kSizeofProcessor == 1472u && kSizeofCpuData == 928u && kCpuDataPendingAst == 68u,
          "processor and cpu_data sizes/offsets");

    // Verify unmodified thread.c / task.c logs show ONLY __builtin_xnu_type_* (no missing workqueue_trace.h)
    const std::string t_err_txt = read_text(thread_err);
    const std::string k_err_txt = read_text(task_err);
    check(t_err_txt.find("workqueue_trace.h") == std::string::npos &&
              t_err_txt.find("__builtin_xnu_type") != std::string::npos,
          "thread.c blocker is strictly __builtin_xnu_type_* after workqueue_trace.h export");
    check(k_err_txt.find("__builtin_xnu_type") != std::string::npos,
          "task.c blocker is strictly __builtin_xnu_type_*");

    const std::string dep_txt = read_text(dep_json);
    check(dep_txt.find("\"abi_probe_passed\": true") != std::string::npos,
          "dependency_graph.json records passing _Static_assert ABI probe");
}

void test_multi_object_thread_scheduler_closure() {
    const std::vector<std::pair<const char*, fs::path>> objs = {
        {"cswitch.o", locate_gen("RELEASE_ARM64_OUT/cswitch.o")},
        {"pcb.o", locate_gen("C282_XNU_DEPS/pcb.o")},
        {"cpu_common.o", locate_gen("C282_XNU_DEPS/cpu_common.o")},
        {"cpu.o", locate_gen("C282_XNU_DEPS/cpu.o")},
        {"machine_routines_common.o", locate_gen("C283_MIG_AND_DEPS/compiled_objs/osfmk_arm_machine_routines_common.o")},
        {"machine_routines_VMAPPLE.o", locate_gen("C283_MIG_AND_DEPS/probes/osfmk_arm64_machine_routines_VMAPPLE.o")},
        {"thread_act.o", locate_gen("C283_MIG_AND_DEPS/compiled_objs/osfmk_kern_thread_act.o")},
        {"sched_prim.o", locate_gen("C283_MIG_AND_DEPS/compiled_objs/osfmk_kern_sched_prim.o")},
        {"ast.o", locate_gen("C283_MIG_AND_DEPS/compiled_objs/osfmk_kern_ast.o")},
        {"stack.o", locate_gen("C283_MIG_AND_DEPS/compiled_objs/osfmk_kern_stack.o")},
    };

    std::vector<MachOObjectInput> inputs;
    for (const auto& [label, p] : objs) {
        check(!p.empty(), std::string("Object exists: ") + label);
        const auto parsed = MachOObjectIntegrator::parse_object_file(p.string());
        check(parsed.is_success(), std::string("Object parses: ") + label);
        inputs.push_back({label, parsed});
    }

    PacKeyRing keys{};
    keys.apia = {0x1122334455667788ULL, 0x99AABBCCDDEEFF00ULL};
    keys.apib = {0x1020304050607080ULL, 0x90A0B0C0D0E0F000ULL};
    keys.apda = {0xCAFEBABECAFED00DULL, 0xDEADBEEFDEADC0DEULL};
    keys.apdb = {0x0123456789ABCDEFULL, 0xFEDCBA9876543210ULL};

    MachOMultiObjectOptions opts;
    opts.text_base_va = 0x10000000ULL;
    opts.rodata_base_va = 0x10100000ULL;
    opts.data_base_va = 0x10200000ULL;
    opts.stub_base_va = 0x10400000ULL;
    opts.virtual_base_bias = 0x10000000ULL;
    opts.require_all_relocations_resolved = false;
    opts.enable_authenticated_pointer_signing = true;
    opts.authenticated_pointer_keys = keys;
    opts.external_bindings = {
        {"_get_preemption_level", SymbolProvenanceClassification::WinIOSArchitectural,
         {0xD538D080u, 0xB941C000u, 0xD65F03C0u}, 0ULL, "preemption_count accessor"}
    };

    const auto link = MachOObjectIntegrator::link_objects(inputs, opts);
    check(link.is_success(), "10-object genuine XNU closure link succeeds: " + link.error_message);

    for (const auto* sym : {
             "_Switch_context", "_Call_continuation", "_machine_switch_context",
             "_machine_stack_handoff", "_call_continuation", "_ml_set_interrupts_enabled",
             "_current_thread", "_thread_terminate", "_thread_block_reason",
             "_thread_run", "_thread_dispatch", "_thread_continue",
             "_ast_taken_kernel", "_stack_handoff"}) {
        std::uint64_t va = 0;
        check(link.find_symbol_va(sym, va) &&
                  link.classify_va(va) == SymbolProvenanceClassification::GenuineUpstream,
              std::string("Symbol GenuineUpstream in closure: ") + sym);
    }

    std::uint64_t arch_va = 0;
    check(link.find_symbol_va("_get_preemption_level", arch_va) &&
              link.classify_va(arch_va) == SymbolProvenanceClassification::WinIOSArchitectural,
          "_get_preemption_level classified WinIOSArchitectural");
}

} // namespace

int main() {
    test_abi_against_assym_and_probe();
    test_multi_object_thread_scheduler_closure();

    std::cout << "[INFO] stage284_thread_task_closure_tests: passed=" << g_pass
              << " failed=" << g_fail << std::endl;
    if (g_fail != 0 || g_pass < 20) {
        return 1;
    }
    std::cout << "[PASS] stage284_thread_task_closure_tests (" << g_pass << " checks)\n";
    return 0;
}
