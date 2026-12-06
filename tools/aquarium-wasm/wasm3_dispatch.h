// Included from wasm3's m3_exec_defs.h, after IM3Operation is declared.
// Keep opcode-to-opcode dispatch off the C stack on Xtensa. Entry and Loop
// still nest dispatch scopes so their return and branch markers unwind normally.
typedef struct AquariumDispatch {
    pc_t pc;
    m3stack_t sp;
    M3MemoryHeader* memory;
    m3reg_t integer;
    f64 number;
} AquariumDispatch;

// The M5 experiment calls wasm3 synchronously from its Arduino loop task.
extern AquariumDispatch* aquariumDispatch;

static inline m3ret_t aquariumContinue(d_m3OpSig)
{
    AquariumDispatch* state = aquariumDispatch;
    state->pc = _pc;
    state->sp = _sp;
    state->memory = _mem;
    state->integer = _r0;
    state->number = _fp0;
    return (m3ret_t)state;
}

static inline m3ret_t aquariumRun(d_m3OpSig)
{
    AquariumDispatch state = { _pc, _sp, _mem, _r0, _fp0 };
    AquariumDispatch* outer = aquariumDispatch;
    aquariumDispatch = &state;
    m3ret_t result;
    do {
        pc_t pc = state.pc;
        result = ((IM3Operation)*pc)(pc + 1, state.sp, state.memory, state.integer, state.number);
    } while (result == (m3ret_t)&state);
    aquariumDispatch = outer;
    return result;
}
