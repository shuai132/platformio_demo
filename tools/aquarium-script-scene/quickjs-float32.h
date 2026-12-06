/* Included after the QuickJS opcode definitions in the opt-in benchmark. */

static inline int js_scene_can_float(JSValue value)
{
    int tag = JS_VALUE_GET_TAG(value);
    if (tag == JS_TAG_FLOAT64)
        return 1;
    if (tag == JS_TAG_INT)
        return (uint32_t)JS_VALUE_GET_INT(value) + 0x01000000u <= 0x02000000u;
    return 0;
}

static inline float js_scene_to_float(JSValue value)
{
    if (JS_VALUE_GET_TAG(value) == JS_TAG_INT)
        return JS_VALUE_GET_INT(value);
    return js_scene_get_float(value);
}

static inline JSValue js_scene_float_result(JSContext *ctx, float value)
{
    if (value > -0x1p24f && value < 0x1p24f) {
        int32_t integer = (int32_t)value;
        /* Exact small integers still use the fast integer representation. */
        if ((float)integer == value && (integer != 0 || !signbit(value)))
            return JS_NewInt32(ctx, integer);
    }
    return js_scene_new_float(value);
}

static inline int js_scene_binary(JSContext *ctx, JSValue *result,
                                  JSValue a, JSValue b, OPCodeEnum op)
{
    float x, y, value;

    if (!js_scene_can_float(a) || !js_scene_can_float(b))
        return 0;
    if (JS_VALUE_IS_BOTH_INT(a, b) && op != OP_div)
        return 0;

    x = js_scene_to_float(a);
    y = js_scene_to_float(b);
    switch (op) {
    case OP_add: value = x + y; break;
    case OP_sub: value = x - y; break;
    case OP_mul: value = x * y; break;
    case OP_div: value = x / y; break;
    case OP_mod: value = fmodf(x, y); break;
    default: return 0;
    }
    *result = js_scene_float_result(ctx, value);
    return 1;
}

static inline int js_scene_compare(JSContext *ctx, JSValue *result,
                                   JSValue a, JSValue b, OPCodeEnum op)
{
    float x, y;
    int ordered;

    if (!js_scene_can_float(a) || !js_scene_can_float(b))
        return 0;

    x = js_scene_to_float(a);
    y = js_scene_to_float(b);
    switch (op) {
    case OP_lt: ordered = x < y; break;
    case OP_lte: ordered = x <= y; break;
    case OP_gt: ordered = x > y; break;
    case OP_gte: ordered = x >= y; break;
    default: return 0;
    }
    *result = JS_NewBool(ctx, ordered);
    return 1;
}

enum {
    SCENE_ABS, SCENE_FLOOR, SCENE_CEIL, SCENE_SQRT, SCENE_COS, SCENE_SIN,
    SCENE_TRUNC, SCENE_FROUND,
};

static JSValue js_scene_math(JSContext *ctx, JSValueConst this_obj,
                             int argc, JSValueConst *argv, int operation)
{
    float value;

    if (argc == 0)
        return JS_NAN;

    if (js_scene_can_float(argv[0])) {
        value = js_scene_to_float(argv[0]);
    } else {
        double converted;
        if (JS_ToFloat64(ctx, &converted, argv[0]))
            return JS_EXCEPTION;
        switch (operation) {
        case SCENE_ABS: return JS_NewFloat64(ctx, fabs(converted));
        case SCENE_FLOOR: return JS_NewFloat64(ctx, floor(converted));
        case SCENE_CEIL: return JS_NewFloat64(ctx, ceil(converted));
        case SCENE_TRUNC: return JS_NewFloat64(ctx, trunc(converted));
        default: value = (float)converted; break;
        }
    }

    switch (operation) {
    case SCENE_ABS: value = fabsf(value); break;
    case SCENE_FLOOR: value = floorf(value); break;
    case SCENE_CEIL: value = ceilf(value); break;
    case SCENE_SQRT: value = sqrtf(value); break;
    case SCENE_COS: value = cosf(value); break;
    case SCENE_SIN: value = sinf(value); break;
    case SCENE_TRUNC: value = truncf(value); break;
    case SCENE_FROUND: break;
    }
    return js_scene_float_result(ctx, value);
}
