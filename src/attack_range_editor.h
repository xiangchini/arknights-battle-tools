#pragma once
// Included inside enemy_overlay after the managed-call helpers.
namespace range_editor {
using attack_range::Shape;
using attack_range::Cell;
using attack_range::View;
static bool ready;
static Il2CppClass *dataClass;
static MethodInfo *dbInstance, *dbData, *currentMode, *getId, *update, *notify, *dataCtor, *dataInit;
static FieldInfo *gridsField, *idField, *directionField;
struct Record { uint32_t uid; int mode; uint32_t original, custom; ULONGLONG seen; };
static Record records[128];
static unsigned serial;

struct Root {
    uint32_t handle;
    explicit Root(Il2CppObject *object) : handle(object ? ir::Api().il2cpp_gchandle_new(object, false) : 0) {}
    ~Root() { if (handle) ir::Api().il2cpp_gchandle_free(handle); }
    Root(const Root &) = delete;
    Root &operator=(const Root &) = delete;
    Il2CppObject *get() const { return handle ? ir::Api().il2cpp_gchandle_get_target(handle) : nullptr; }
};
static void Text(Il2CppObject *object, char *out, int capacity) {
    out[0] = 0;
    if (!object) return;
    auto *s = reinterpret_cast<Il2CppString *>(object);
    int n = WideCharToMultiByte(CP_UTF8, 0, reinterpret_cast<const wchar_t *>(ir::Api().il2cpp_string_chars(s)),
        ir::Api().il2cpp_string_length(s), out, capacity-1, nullptr, nullptr);
    if (n > 0) out[n] = 0;
}
static bool Same(Il2CppObject *a, Il2CppObject *b) {
    if (!a || !b) return a == b;
    auto *x = reinterpret_cast<Il2CppString *>(a), *y = reinterpret_cast<Il2CppString *>(b);
    const int n = ir::Api().il2cpp_string_length(x);
    return n == ir::Api().il2cpp_string_length(y) &&
        !memcmp(ir::Api().il2cpp_string_chars(x), ir::Api().il2cpp_string_chars(y), n*sizeof(Il2CppChar));
}
static Il2CppObject *Table() { auto *db = Call(dbInstance); return db ? Call(dbData, db) : nullptr; }
static MethodInfo *ObjectMethod(Il2CppObject *object, const char *name, int argc) {
    return object ? Method(object->klass, name, argc) : nullptr;
}
static Il2CppObject *Lookup(Il2CppObject *table, Il2CppObject *id) {
    Il2CppObject *result = nullptr; bool found = false;
    void *args[] = {id, &result};
    if (!table || !id || !Value(ObjectMethod(table, "TryGetValue", 2), table, found, args) || !found) return nullptr;
    return result;
}
static void Remove(Il2CppObject *table, Il2CppObject *id) {
    if (!table || !id) return;
    bool removed; void *args[] = {id}; Value(ObjectMethod(table, "Remove", 1), table, removed, args);
}
static Record *FindRecord(uint32_t uid, int mode) {
    for (auto &r : records) if (r.uid == uid && r.mode == mode) return &r;
    return nullptr;
}
static void Release(Record &r) {
    if (r.original) ir::Api().il2cpp_gchandle_free(r.original);
    if (r.custom) ir::Api().il2cpp_gchandle_free(r.custom);
    r = {};
}
static void Seen(uint32_t uid) {
    for (auto &r : records) if (r.uid == uid) r.seen = GetTickCount64();
}
static void Read(Il2CppObject *unit, uint32_t uid, View &view) {
    if (!ready || !Value(currentMode, unit, view.mode)) return;
    auto *record = FindRecord(uid, view.mode); view.canRestore = record && record->original;
    void *modeArgs[] = {&view.mode};
    auto *id = Call(getId, unit, modeArgs);
    Text(id, view.id, sizeof(view.id));
    auto *data = Lookup(Table(), id);
    auto *list = data ? ir::ReadFieldObject(data, gridsField) : nullptr;
    int count;
    if (!list || !Value(ObjectMethod(list, "get_Count", 0), list, count) || count < 0 || count > attack_range::MaxCells) return;
    auto *item = ObjectMethod(list, "get_Item", 1);
    for (int i = 0; i < count; ++i) {
        void *args[] = {&i}; Cell cell;
        if (!Value(item, list, cell, args) || !attack_range::Add(view.shape, cell.row, cell.col)) return;
    }
    view.valid = true;
}
static bool Set(Il2CppObject *unit, Il2CppObject *id, int mode) {
    bool ok; void *args[] = {id, &mode}; Call(update, unit, args, &ok);
    if (!ok) return false;
    auto *method = ir::Api().il2cpp_object_get_virtual_method(unit, notify);
    Call(method, unit, nullptr, &ok);
    if (!ok) return false;
    void *modeArgs[] = {&mode};
    return Same(Call(getId, unit, modeArgs), id);
}
static bool Apply(Il2CppObject *unit, uint32_t uid, int mode, const Shape &shape, bool restore) {
    int actualMode;
    if (!ready || !Value(currentMode, unit, actualMode) || actualMode != mode || (!restore && !attack_range::Valid(shape))) return false;
    Root table(Table());
    if (!table.get()) return false;
    auto *record = FindRecord(uid, mode);
    if (restore) {
        if (!record || !record->original) return false;
        auto *original = ir::Api().il2cpp_gchandle_get_target(record->original);
        if (!Lookup(table.get(), original) || !Set(unit, original, mode)) return false;
        Remove(table.get(), ir::Api().il2cpp_gchandle_get_target(record->custom));
        Release(*record); return true;
    }
    if (!record) for (auto &r : records) if (!r.uid) { record = &r; break; }
    if (!record) return false;
    void *modeArgs[] = {&mode}; Root previous(Call(getId, unit, modeArgs));
    auto *templateData = Lookup(table.get(), previous.get());
    auto *templateList = templateData ? ir::ReadFieldObject(templateData, gridsField) : nullptr;
    if (!templateList) return false;
    auto *listClass = templateList->klass;
    auto *ctor = Method(listClass, ".ctor", 0), *add = Method(listClass, "Add", 1);
    if (!ctor || !add) return false;
    Root data(ir::Api().il2cpp_object_new(dataClass));
    Root list(ir::Api().il2cpp_object_new(listClass));
    if (!data.get() || !list.get()) return false;
    bool ok; Call(dataCtor, data.get(), nullptr, &ok); if (!ok) return false;
    Call(ctor, list.get(), nullptr, &ok); if (!ok) return false;
    for (int i = 0; i < shape.count; ++i) {
        Cell cell = shape.cells[i]; void *args[] = {&cell}; Call(add, list.get(), args, &ok); if (!ok) return false;
    }
    char key[128];
    snprintf(key, sizeof(key), "codex_range_%lu_%llu_%u_%d_%u", static_cast<unsigned long>(GetCurrentProcessId()),
        static_cast<unsigned long long>(GetTickCount64()), uid, mode, ++serial);
    Root id(reinterpret_cast<Il2CppObject *>(ir::Api().il2cpp_string_new(key)));
    if (!id.get()) return false;
    int direction = 0; // RangeData.RANGE_STANDARD_DIRECTION = UP.
    ir::Api().il2cpp_field_set_value_object(data.get(), idField, id.get());
    ir::Api().il2cpp_field_set_value_object(data.get(), gridsField, list.get());
    if (!ir::WriteField(data.get(), directionField, &direction)) return false;
    Call(dataInit, data.get(), nullptr, &ok); if (!ok) return false;
    const uint32_t savedOriginal = record->uid ? 0 : ir::Api().il2cpp_gchandle_new(previous.get(), false);
    const uint32_t savedCustom = ir::Api().il2cpp_gchandle_new(id.get(), false);
    if ((!record->uid && !savedOriginal) || !savedCustom) {
        if (savedOriginal) ir::Api().il2cpp_gchandle_free(savedOriginal);
        if (savedCustom) ir::Api().il2cpp_gchandle_free(savedCustom);
        return false;
    }
    void *args[] = {id.get(), data.get()}; Call(ObjectMethod(table.get(), "Add", 2), table.get(), args, &ok);
    if (ok && Set(unit, id.get(), mode)) {
        if (record->custom) {
            Remove(table.get(), ir::Api().il2cpp_gchandle_get_target(record->custom));
            ir::Api().il2cpp_gchandle_free(record->custom);
        }
        if (!record->uid) record->original = savedOriginal;
        record->uid = uid; record->mode = mode; record->custom = savedCustom; record->seen = GetTickCount64();
        return true;
    }
    // Keep the new definition if rollback fails: a live mode may still reference it.
    if (ok && Set(unit, previous.get(), mode)) Remove(table.get(), id.get());
    if (savedOriginal) ir::Api().il2cpp_gchandle_free(savedOriginal);
    ir::Api().il2cpp_gchandle_free(savedCustom);
    return false;
}
static void Init() {
    auto &api = ir::Api();
    auto *db = FindClass("Torappu", "RangeDB"), *unit = FindClass("Torappu.Battle", "Unit");
    dataClass = FindClass("Torappu", "RangeData");
    dbInstance = Method(db, "get_instance", 0); dbData = Method(db, "get_data", 0);
    currentMode = Method(unit, "get_currentModeIndex", 0); getId = Method(unit, "GetRangeIdByModeIndex", 1);
    update = Method(unit, "UpdateAttackRange", 2); notify = Method(unit, "OnAttackRangeChanged", 0);
    dataCtor = Method(dataClass, ".ctor", 0); dataInit = Method(dataClass, "OnInit", 0);
    if (dataClass) {
        gridsField = ir::ClassField(dataClass, "grids"); idField = ir::ClassField(dataClass, "id");
        directionField = ir::ClassField(dataClass, "direction");
    }
    uint32_t align;
    auto *grid = FindClass("Torappu", "GridPosition");
    ready = dataClass && dbInstance && dbData && currentMode && getId && update && notify && dataCtor && dataInit &&
        gridsField && idField && directionField && api.il2cpp_object_new && api.il2cpp_gchandle_new &&
        api.il2cpp_gchandle_free && api.il2cpp_gchandle_get_target && api.il2cpp_field_set_value_object &&
        api.il2cpp_string_new && api.il2cpp_class_value_size && grid && api.il2cpp_class_value_size(grid, &align) == sizeof(Cell);
    Log("[range] Custom attack range metadata: %s", ready ? "ready" : "unavailable");
}
static void Sweep() {
    // Only called after a completed active-unit scan on the Unity thread.
    for (auto &r : records) if (r.uid && GetTickCount64()-r.seen > 3000) {
        Remove(Table(), ir::Api().il2cpp_gchandle_get_target(r.custom)); Release(r);
    }
}
static void Shutdown() {
    // Definitions currently used by units stay in RangeDB, so unloading needs no callbacks.
    for (auto &r : records) Release(r);
}
} // namespace range_editor
