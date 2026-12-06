"""Opt-in numeric fast paths for the benchmark's pinned 32-bit QuickJS port."""

from pathlib import Path


def replace_once(source, old, new):
    if source.count(old) != 1:
        raise SystemExit("Unexpected QuickJS 2024-01-13 source at " + old.splitlines()[0])
    return source.replace(old, new, 1)


def insert_in_function(source, function, anchor, statement):
    start = source.index(function)
    pos = source.index(anchor, start)
    return source[:pos] + statement + source[pos:]


def patch_float32(target):
    header = target / "quickjs.h"
    text = header.read_text()
    start = text.index("#elif defined(JS_NAN_BOXING)")
    end = text.index("#else /* !JS_NAN_BOXING */", start)
    boxing = text[start:end]
    # The exact tag JS_TAG_FLOAT64 is unused by normal binary64 encoding.
    boxing = replace_once(boxing, "static inline double JS_VALUE_GET_FLOAT64(JSValue v)", """
static inline float js_scene_get_float(JSValue v)
{
    union { uint32_t bits; float number; } u;
    u.bits = (uint32_t)v;
    return u.number;
}

static inline double JS_VALUE_GET_FLOAT64(JSValue v)""")
    boxing = replace_once(boxing, "    u.v = v;", """    if (JS_VALUE_GET_TAG(v) == JS_TAG_FLOAT64)
        return js_scene_get_float(v);
    u.v = v;""")
    boxing = replace_once(boxing, "static inline JSValue __JS_NewFloat64", """
static inline JSValue js_scene_new_float(float value)
{
    union { uint32_t bits; float number; } u;
    u.number = value;
    if ((u.bits & 0x7fffffffu) > 0x7f800000u)
        return JS_NAN;
    return JS_MKVAL(JS_TAG_FLOAT64, u.bits);
}

static inline JSValue __JS_NewFloat64""")
    boxing = replace_once(boxing, "    u.d = d;", """    u.d = d;
    /* Keep larger values, including uint32 hash inputs, in binary64. */
    if ((u.u64 & 0x7fffffffffffffffuLL) < 0x4170000000000000uLL)
        return js_scene_new_float((float)d);""")
    header.write_text(text[:start] + boxing + text[end:])

    core = target / "quickjs.c"
    text = core.read_text()
    text = replace_once(text, "static no_inline __exception int js_binary_arith_slow(JSContext *ctx, JSValue *sp,",
                        '#include "quickjs-float32.h"\n\nstatic no_inline __exception int js_binary_arith_slow(JSContext *ctx, JSValue *sp,')
    for start, condition in (
        ("static no_inline __exception int js_binary_arith_slow(", "js_scene_binary(ctx, &sp[-2], op1, op2, op)"),
        ("static no_inline __exception int js_add_slow(", "js_scene_binary(ctx, &sp[-2], op1, op2, OP_add)"),
        ("static no_inline int js_relational_slow(", "js_scene_compare(ctx, &sp[-2], op1, op2, op)"),
    ):
        text = insert_in_function(text, start, "    tag1 = JS_VALUE_GET_NORM_TAG(op1);",
                                  f"    if ({condition})\n        return 0;\n")

    dispatch = text.index("        CASE(OP_add):")
    for operation in ("add", "sub", "mul"):
        opcode = f"        CASE(OP_{operation}):"
        text = text[:dispatch] + insert_in_function(text[dispatch:], opcode, "                } else if (JS_VALUE_IS_BOTH_FLOAT(op1, op2)) {",
                                  f"                }} else if (js_scene_binary(ctx, &sp[-2], op1, op2, OP_{operation})) {{\n"
                                  "                    sp--;\n")
    start = text.index("        CASE(OP_div):", dispatch)
    pos = text.index("                if (likely(JS_VALUE_IS_BOTH_INT(op1, op2))) {", start)
    text = text[:pos] + text[pos:].replace("                if (likely(JS_VALUE_IS_BOTH_INT(op1, op2))) {",
        "                if (js_scene_binary(ctx, &sp[-2], op1, op2, OP_div)) {\n"
        "                    sp--;\n"
        "                } else if (likely(JS_VALUE_IS_BOTH_INT(op1, op2))) {", 1)

    for name, original in (("abs", "fabs"), ("floor", "floor"), ("ceil", "ceil"),
                           ("sqrt", "sqrt"), ("cos", "cos"), ("sin", "sin"),
                           ("trunc", "trunc"), ("fround", "js_math_fround")):
        text = replace_once(text, f'JS_CFUNC_SPECIAL_DEF("{name}", 1, f_f, {original} )',
                            f'JS_CFUNC_MAGIC_DEF("{name}", 1, js_scene_math, SCENE_{name.upper()} )')
    core.write_text(text)
    include = Path(__file__).with_name("quickjs-float32.h")
    (target / include.name).write_bytes(include.read_bytes())
