#pragma once

#include <cstddef>
#include <cstdint>

namespace winios::kernel::xnu_abi {

// Compiler-derived ABI offsets and structure sizes for Apple XNU xnu-10002.1.13
// (ARM64_BOARD_CONFIG_T8101/T8103, arm64e, LP64) verified against:
//   - RELEASE_ARM64_OUT/assym.s
//   - RELEASE_ARM64_OUT/record_layouts.txt
//   - Clang 22.1.8 -fdump-record-layouts & _Static_assert probe

// struct thread (osfmk/kern/thread.h)
inline constexpr std::size_t kSizeofThread              = 1328;
inline constexpr std::size_t kThreadWaitq               = 40;
inline constexpr std::size_t kThreadRunq                = 32;
inline constexpr std::size_t kThreadWaitEvent           = 24;
inline constexpr std::size_t kThreadWaitResult          = 208;
inline constexpr std::size_t kThreadContinuation        = 216;
inline constexpr std::size_t kThreadParameter           = 224;
inline constexpr std::size_t kThreadKernelStack         = 232;
inline constexpr std::size_t kThreadReservedStack       = 240;
inline constexpr std::size_t kThreadMachine             = 248;
inline constexpr std::size_t kSizeofMachineThread       = 232;
inline constexpr std::size_t kThreadUpcb                = 272; // TH_UPCB (ptrauth 2,1,7825)
inline constexpr std::size_t kThreadDebugData           = 320; // ACT_DEBUGDATA
inline constexpr std::size_t kThreadCthreadSelf         = 328; // TH_CTH_SELF
inline constexpr std::size_t kThreadArmMachineFlags     = 340; // TH_ARM_MACHINE_FLAGS
inline constexpr std::size_t kThreadKstackptr           = 344; // TH_KSTACKPTR (ptrauth 2,1,27970 = 0x6D42)
inline constexpr std::size_t kThreadCpuDatap            = 440; // ACT_CPUDATAP
inline constexpr std::size_t kThreadPreemptionCount     = 448; // ACT_PREEMPT_CNT
inline constexpr std::size_t kThreadRopPid              = 456; // TH_ROP_PID
inline constexpr std::size_t kThreadJopPid              = 464; // TH_JOP_PID
inline constexpr std::size_t kThreadState               = 480;
inline constexpr std::size_t kThreadSchedMode           = 484;
inline constexpr std::size_t kThreadSchedFlags          = 504;
inline constexpr std::size_t kThreadSchedPri            = 508; // int16_t
inline constexpr std::size_t kThreadBasePri             = 510; // int16_t
inline constexpr std::size_t kThreadSuspendCount        = 522; // int16_t
inline constexpr std::size_t kThreadIotierOverride      = 524; // TH_IOTIER_OVERRIDE
inline constexpr std::size_t kThreadLastProcessor       = 648;
inline constexpr std::size_t kThreadChosenProcessor     = 656;
inline constexpr std::size_t kThreadCSwitch             = 716;
inline constexpr std::size_t kThreadPSwitch             = 720;
inline constexpr std::size_t kThreadPsSwitch            = 724;
inline constexpr std::size_t kThreadUserStopCount       = 920; // int32_t
inline constexpr std::size_t kThreadRecover             = 944; // TH_RECOVER
inline constexpr std::size_t kThreadTro                 = 984; // t_tro
inline constexpr std::size_t kThreadMap                 = 992; // map
inline constexpr std::size_t kThreadWaitTimerActive     = 1016; // uint16_t
inline constexpr std::size_t kThreadLifecycleFlagsByte  = 1019; // bitfields: active(0), ipc_active(1), started(2), suspend_parked(6)
inline constexpr std::uint8_t kThreadActiveBit          = 0x01u;
inline constexpr std::uint8_t kThreadIpcActiveBit       = 0x02u;
inline constexpr std::uint8_t kThreadStartedBit         = 0x04u;
inline constexpr std::uint8_t kThreadSuspendParkedBit   = 0x40u;
inline constexpr std::size_t kThreadAst                 = 1020; // ast
inline constexpr std::size_t kThreadMutex               = 1024; // mutex
inline constexpr std::size_t kThreadId                  = 1176; // TH_THREAD_ID
inline constexpr std::uint16_t kThreadKstackptrDisc     = 0x6D42u; // 27970
inline constexpr std::uint16_t kThreadContinueDisc      = 0xD507u; // 54535 (THREAD_CONTINUE_T_DISC)
inline constexpr std::uint16_t kVmMapPmapDisc           = 0x250Cu; // 9484

// struct thread_ro (osfmk/kern/thread.h)
inline constexpr std::size_t kSizeofThreadRo            = 96;
inline constexpr std::size_t kThreadRoOwner             = 0;
inline constexpr std::size_t kThreadRoTask              = 32;
inline constexpr std::size_t kThreadRoSelfPort          = 48;

// struct task (osfmk/kern/task.h)
inline constexpr std::size_t kSizeofTask                = 1600;
inline constexpr std::size_t kTaskLock                  = 0;
inline constexpr std::size_t kTaskRefCount              = 16;
inline constexpr std::size_t kTaskActive                = 20;
inline constexpr std::size_t kTaskUniqueid              = 32;
inline constexpr std::size_t kTaskMap                   = 40;
inline constexpr std::size_t kTaskThreadCount           = 128;
inline constexpr std::size_t kTaskActiveThreadCount     = 132;
inline constexpr std::size_t kTaskRopPid                = 816;
inline constexpr std::size_t kTaskJopPid                = 824;
inline constexpr std::size_t kTaskBsdInfoRo             = 944;
inline constexpr std::size_t kTaskFlags                 = 992;

// struct processor (osfmk/kern/processor.h)
inline constexpr std::size_t kSizeofProcessor           = 1472;
inline constexpr std::size_t kProcessorState            = 0;
inline constexpr std::size_t kProcessorActiveThread     = 16;
inline constexpr std::size_t kProcessorIdleThread       = 24;
inline constexpr std::size_t kProcessorStartupThread    = 32;
inline constexpr std::size_t kProcessorSetPtr           = 40;
inline constexpr std::size_t kProcessorCurrentPri       = 48;
inline constexpr std::size_t kProcessorCpuId            = 84;
inline constexpr std::size_t kProcessorFirstTimeslice   = 120;
inline constexpr std::size_t kProcessorRunq             = 512;
inline constexpr std::size_t kProcessorPrimary          = 1392;

// struct waitq & struct run_queue & struct processor_set (C286 compiler-verified)
inline constexpr std::size_t kSizeofWaitq               = 24;
inline constexpr std::size_t kSizeofRunQueue            = 816;
inline constexpr std::size_t kRunQueueHighq             = 0;
inline constexpr std::size_t kRunQueueBitmap            = 8;
inline constexpr std::size_t kRunQueueCount             = 24;
inline constexpr std::size_t kRunQueueUrgency           = 28;
inline constexpr std::size_t kRunQueueQueues            = 32;
inline constexpr std::size_t kSizeofProcessorSet        = 16000;
inline constexpr std::size_t kPsetId                    = 0;
inline constexpr std::size_t kPsetOnlineProcessorCount  = 4;
inline constexpr std::size_t kPsetLastChosen            = 20;
inline constexpr std::size_t kPsetCpuBitmask            = 88;
inline constexpr std::size_t kPsetRecommendedBitmask    = 96;
inline constexpr std::size_t kPsetCpuStateMap           = 104;
inline constexpr std::size_t kPsetPrimaryMap            = 160;
inline constexpr std::size_t kPsetCpuAvailableMap       = 176;
inline constexpr std::size_t kPsetSchedLock             = 256;
inline constexpr std::size_t kPsetRunq                  = 272;
inline constexpr std::size_t kPsetNodePtr               = 15664;
inline constexpr std::size_t kPsetPreferredLastChosen   = 15920;
inline constexpr std::size_t kSizeofPsetNode            = 80;

// struct cpu_data (osfmk/arm/cpu_data_internal.h)
inline constexpr std::size_t kSizeofCpuData             = 928; // cdSize
inline constexpr std::size_t kCpuDataNumber             = 0;   // CPU_NUMBER_GS
inline constexpr std::size_t kCpuDataIstackptr          = 16;  // CPU_ISTACKPTR
inline constexpr std::size_t kCpuDataIntstackTop        = 24;  // CPU_INTSTACK_TOP
inline constexpr std::size_t kCpuDataExcepstackTop      = 32;  // CPU_EXCEPSTACK_TOP
inline constexpr std::size_t kCpuDataActiveThread       = 40;  // CPU_ACTIVE_THREAD
inline constexpr std::size_t kCpuDataCpuId              = 56;  // cpu_id
inline constexpr std::size_t kCpuDataSignal             = 64;  // cpu_signal
inline constexpr std::size_t kCpuDataPendingAst         = 68;  // CPU_PENDING_AST
inline constexpr std::size_t kCpuDataIntState           = 192; // CPU_INT_STATE
inline constexpr std::size_t kCpuDataPhysId             = 440; // CPU_PHYS_ID
inline constexpr std::size_t kCpuDataRopKey             = 496; // CPU_ROP_KEY
inline constexpr std::size_t kCpuDataJopKey             = 504; // CPU_JOP_KEY
inline constexpr std::size_t kCpuDataTpidrEl0           = 920; // CPU_TPIDR_EL0
inline constexpr std::size_t kSizeofCpuDataEntry        = 16;  // cdeSize

// C287 compiler-verified thread termination, task, and processor_state_t constants
inline constexpr std::size_t kThreadTurnstile           = 48;
inline constexpr std::size_t kThreadOptions             = 192;
inline constexpr std::size_t kThreadWakeActive          = 194;
inline constexpr std::size_t kThreadPriorityFloorCount  = 520;
inline constexpr std::size_t kThreadRefCount            = 528;
inline constexpr std::size_t kThreadRwlockCount         = 532;
inline constexpr std::size_t kThreadDepressTimerActive  = 548;
inline constexpr std::size_t kThreadDepressTimer        = 552;
inline constexpr std::size_t kThreadBoundProcessor      = 640;
inline constexpr std::size_t kThreadThreads             = 952;
inline constexpr std::size_t kThreadTaskThreads         = 968;
inline constexpr std::size_t kThreadHandoffThread       = 1000;
inline constexpr std::size_t kThreadWaitTimer           = 1008;
inline constexpr std::size_t kTaskHalting               = 22;
inline constexpr std::size_t kTaskThreads               = 88;
inline constexpr std::uint32_t kProcessorStateOffLine   = 0u;
inline constexpr std::uint32_t kProcessorStateIdle      = 4u;
inline constexpr std::uint32_t kProcessorStateDispatching = 5u;
inline constexpr std::uint32_t kProcessorStateRunning   = 6u;

// Key AST / thread state / sched_flags / kern_return bits
inline constexpr std::uint32_t kAstUrgent               = 0x04u;
inline constexpr std::uint32_t kAstApc                  = 0x20u;
inline constexpr std::uint32_t kThWait                  = 0x01u;
inline constexpr std::uint32_t kThSusp                  = 0x02u;
inline constexpr std::uint32_t kThRun                   = 0x04u;
inline constexpr std::uint32_t kThUnint                 = 0x08u;
inline constexpr std::uint32_t kThTerminate             = 0x10u;
inline constexpr std::uint32_t kThTerminate2            = 0x20u;
inline constexpr std::uint32_t kThIdle                  = 0x80u;
inline constexpr std::uint32_t kThSflagAbort            = 0x0010u;
inline constexpr std::uint32_t kThSflagAbortSafely      = 0x0020u;
inline constexpr std::uint32_t kThSflagDepress          = 0x0040u;
inline constexpr std::uint32_t kKernSuccess             = 0u;
inline constexpr std::uint32_t kKernInvalidArgument     = 4u;
inline constexpr std::uint32_t kKernFailure             = 5u;

// C288 compiler-verified timer_call, IPC, VM/pmap & processor/clock constants
inline constexpr std::size_t kSizeofTimerCall           = 128;
inline constexpr std::size_t kSizeofIpcObject           = 8;
inline constexpr std::size_t kSizeofIpcSpace            = 120;
inline constexpr std::size_t kSizeofIpcEntry            = 24;
inline constexpr std::size_t kSizeofIpcMqueue           = 32;
inline constexpr std::size_t kSizeofIpcPort             = 144;
inline constexpr std::size_t kSizeofIpcKmsg             = 80;
inline constexpr std::size_t kSizeofVmMap               = 160;
inline constexpr std::size_t kSizeofVmMapEntry          = 80;
inline constexpr std::size_t kSizeofVmObject            = 224;
inline constexpr std::size_t kSizeofPmap                = 224;

inline constexpr std::size_t kProcessorStartingPri      = 80;
inline constexpr std::size_t kProcessorQuantumEnd       = 88;
inline constexpr std::size_t kProcessorLastDispatch     = 96;
inline constexpr std::size_t kProcessorDeadline         = 112;
inline constexpr std::size_t kProcessorSelf             = 1408;
inline constexpr std::size_t kPsetNode                  = 15664;
inline constexpr std::size_t kCpuDataActiveStack        = 48;
inline constexpr std::size_t kCpuDataRtcPop             = 256;

inline constexpr std::size_t kIpcObjectBits             = 0;
inline constexpr std::size_t kIpcObjectReferences       = 4;
inline constexpr std::size_t kIpcSpaceLock              = 0;
inline constexpr std::size_t kIpcSpaceBits              = 16;
inline constexpr std::size_t kIpcSpaceTable             = 32;
inline constexpr std::size_t kIpcPortObject             = 0;
inline constexpr std::size_t kIpcPortMessages           = 32;
inline constexpr std::size_t kIpcPortMscount            = 124;
inline constexpr std::size_t kIpcPortSrights            = 128;
inline constexpr std::size_t kIpcMqueueMsgcount         = 16;
inline constexpr std::size_t kIpcMqueueQlimit           = 18;

inline constexpr std::size_t kPmapTte                   = 0;
inline constexpr std::size_t kPmapTtep                  = 8;
inline constexpr std::size_t kPmapMin                   = 16;
inline constexpr std::size_t kPmapMax                   = 24;
inline constexpr std::size_t kPmapRefCount              = 184;
inline constexpr std::size_t kPmapHwAsid                = 196;
inline constexpr std::size_t kArmPgShift                = 14;
inline constexpr std::size_t kArmPgBytes                = 16384;

// Campaign 289: Physical-memory, VM map/submap, pmap & linker-set ABI constants
inline constexpr std::size_t kVmMapSize                 = 160;
inline constexpr std::size_t kVmMapEntrySize            = 80;
inline constexpr std::size_t kVmMapLinksSize            = 32;
inline constexpr std::size_t kStartupEntrySize          = 24;
inline constexpr std::uint64_t kC289PhysPoolStateVa     = 0x00783400ULL;
inline constexpr std::uint64_t kC289KernelPmapVa        = 0x00783500ULL;
inline constexpr std::uint64_t kC289KernelL3TableVa     = 0x00784000ULL;
inline constexpr std::uint64_t kC289DefaultPhysStartPn  = 0x200ULL; // 0x00800000
inline constexpr std::uint64_t kC289DefaultPhysEndPn    = 0x300ULL; // 0x00C00000 (256 x 16 KiB pages)
inline constexpr std::uint64_t kC289DefaultVspaceStart  = 0x00C00000ULL;
inline constexpr std::uint64_t kC289DefaultVspaceEnd    = 0x00F00000ULL;

// Campaign 292: 1,024-page ownership, 48-bit TTBR1/TTBR0 & kmem_page_meta ABI constants
inline constexpr std::uint64_t kC292TotalGuestPages     = 1024ULL; // 16 MiB / 16 KiB
inline constexpr std::uint64_t kC292PtReserveStartPn    = 0x300ULL; // 0x00C00000 (64 pages = 1 MiB)
inline constexpr std::uint64_t kC292PtReserveEndPn      = 0x340ULL; // 0x00D00000
inline constexpr std::uint64_t kC292HighResvEndPn       = 0x400ULL; // 0x01000000 (16 MiB cap)
inline constexpr std::uint64_t kC292PtPoolStateVa       = 0x00783450ULL; // +0x00: next_pn, +0x08: end_pn, +0x10: alloc_cnt, +0x18: fail_cnt
inline constexpr std::uint64_t kC292Ttbr0RootVa         = 0x00784000ULL; // 16 KiB L2 identity/TTBR0 root
inline constexpr std::uint64_t kC292Ttbr1L1Va           = 0x00788000ULL; // 16 KiB TTBR1 L1 root
inline constexpr std::uint64_t kC292Ttbr1L0Va           = 0x0078C000ULL; // 48-bit TTBR1 L0 root (2 entries)
inline constexpr std::size_t   kSizeofKmemPageMeta      = 24;
inline constexpr std::size_t   kKmemPageMetaMarkerOff   = 4;
inline constexpr std::size_t   kKmemFronts              = 6;

// Campaign 293: Compiler-derived Zone Allocator & Kalloc ABI constants (RELEASE_ARM64_OUT)
inline constexpr std::size_t   kSizeofZone              = 192;
inline constexpr std::size_t   kAlignofZone             = 64;
inline constexpr std::size_t   kZoneSelfOff             = 0;
inline constexpr std::size_t   kZoneStatsOff            = 8;
inline constexpr std::size_t   kZoneNameOff             = 16;
inline constexpr std::size_t   kZoneElemSizeOff         = 52;
inline constexpr std::size_t   kZoneChunkPagesOff       = 56;
inline constexpr std::size_t   kZoneChunkElemsOff       = 58;
inline constexpr std::size_t   kZoneLockOff             = 128;
inline constexpr std::size_t   kZoneWiredCurOff         = 140;
inline constexpr std::size_t   kZoneElemsFreeOff        = 168;
inline constexpr std::size_t   kZoneElemsAvailOff       = 172;
inline constexpr std::size_t   kSizeofZoneView          = 32;
inline constexpr std::size_t   kSizeofKallocTypeView    = 64;
inline constexpr std::size_t   kSizeofZonePva           = 4;
inline constexpr std::uint64_t kC293UthreadSizeVa       = 0x00783480ULL;

// Campaign 294: Compiler-derived VM Object & Page Queue ABI constants (RELEASE_ARM64_OUT)
inline constexpr std::size_t   kAlignofVmObjectStore    = 64;
inline constexpr std::size_t   kVmObjectMemqOff         = 0;
inline constexpr std::size_t   kVmObjectLockOff         = 8;
inline constexpr std::size_t   kVmObjectSizeOff         = 24;
inline constexpr std::size_t   kVmObjectMemqHintOff     = 32;
inline constexpr std::size_t   kVmObjectRefCountOff     = 40;
inline constexpr std::size_t   kVmObjectResidentCountOff = 44;
inline constexpr std::size_t   kVmObjectWiredCountOff   = 48;
inline constexpr std::size_t   kVmObjectWimgBitsOff     = 164;
inline constexpr std::uint64_t kVmPagePackedPtrBase     = 0xFFFFFE0000000000ULL;
inline constexpr std::uint32_t kVmPagePackedPtrShift    = 6u;

} // namespace winios::kernel::xnu_abi
