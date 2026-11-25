#pragma once
#include <cmath>
#include "ui/ui_api.h"
#include "range_shape.h"

// All managed calls run after BattleController.Update on the Unity thread.
// The render thread receives only copied viewport coordinates and UTF-8 text.
namespace enemy_overlay {
struct Vec3 { float x, y, z; };
struct Vec2 { float x, y; };
struct Marker {
    Vec3 foot, head; char label[160]; uint32_t uid;
    bool friendly, enemyBody, hpValid; double hp, maxHp;
};
struct Details {
    bool valid; uint32_t uid; bool friendly, enemyBody; char label[160];
    double hp, maxHp, def, resistance, rawMaxHp, rawDef, rawResistance;
    double attack, rawAttack, rawBlock; int block;
    Vec2 map; float height;
    attack_range::View range;
};
struct Snapshot { ULONGLONG tick; int count; Marker markers[512]; Details detail; };
enum EditKind { Hp, MaxHp, Defense, Resistance, Move, MoveClick, MakeAlly, Attack, Block, CustomRange, RestoreRange };
struct Edit { EditKind kind; uint32_t uid; double value; Vec2 map; int rangeMode; attack_range::Shape range; };
static Edit queue[16];
static int queueCount;
static uint32_t selectedUid;
static bool focusTab;
static bool pickingDestination;
static char editStatus[180] = "尚未提交修改";
static SRWLOCK lock = SRWLOCK_INIT;
static SRWLOCK updateLock = SRWLOCK_INIT;
static Snapshot snapshot = {};
static volatile LONG enabled = 1, stopping = 0, active = 0, failures = 0;
static bool boxes = true, labels = true, healthLabels = true;
static MethodInfo *findObjects, *cameraGetter, *viewport, *position, *alive, *identifier;
static Il2CppClass *enemyClass, *cameraClass, *characterClass;
static MethodInfo *uidGetter, *hpGetter, *maxHpGetter, *defGetter, *resGetter,
    *attributesGetter, *rawGetter, *overwrite, *setHp, *mapGetter, *heightGetter, *moveTo;
static MethodInfo *battleMap, *tileAtScreen, *screenWidth, *screenHeight, *sideGetter;
static MethodInfo *switchSide, *attackGetter, *blockGetter;
static void *updateTarget;
using UpdateFn = void (*)(Il2CppObject *, const MethodInfo *);
static UpdateFn originalUpdate;
static ULONGLONG lastSample;
static const char *UnitKind(bool enemyBody, bool friendly) {
    return enemyBody ? (friendly ? "友方敌人" : "敌人") : "干员";
}

// FindClass is excluded by this project's IL2CPP_CORE_NO_STL build.
static Il2CppClass *FindClass(const char *ns, const char *name) {
    auto &api = ir::Api();
    size_t count = 0;
    auto **assemblies = api.il2cpp_domain_get_assemblies(ir::Domain(), &count);
    for (size_t i = 0; assemblies && i < count; ++i) {
        auto *image = api.il2cpp_assembly_get_image(assemblies[i]);
        if (auto *klass = api.il2cpp_class_from_name(image, ns, name)) return klass;
    }
    return nullptr;
}

static MethodInfo *Method(Il2CppClass *klass, const char *name, int argc) {
    for (; klass; klass = ir::Api().il2cpp_class_get_parent(klass))
        if (auto *m = ir::ClassMethod(klass, name, argc)) return m;
    return nullptr;
}
static Il2CppObject *Call(MethodInfo *method, void *object = nullptr, void **args = nullptr, bool *ok = nullptr) {
    if (ok) *ok = false;
    if (!method) return nullptr;
    Il2CppException *exception = nullptr;
    auto *result = ir::Api().il2cpp_runtime_invoke(method, object, args, &exception);
    if (exception) { InterlockedIncrement(&failures); return nullptr; }
    if (ok) *ok = true;
    return result;
}
template<class T> static bool Value(MethodInfo *method, void *object, T &out, void **args = nullptr) {
    auto *boxed = Call(method, object, args);
    if (!boxed) return false;
    auto *data = ir::Api().il2cpp_object_unbox(boxed);
    if (!data) return false;
    memcpy(&out, data, sizeof(T));
    return true;
}
static _Il2CppArray *Find(Il2CppClass *klass) {
    auto *type = ir::Api().il2cpp_type_get_object(ir::Api().il2cpp_class_get_type(klass));
    bool inactive = false;
    void *args[] = {type, &inactive};
    return reinterpret_cast<_Il2CppArray *>(Call(findObjects, nullptr, args));
}
static Il2CppObject **Items(_Il2CppArray *array) {
    return reinterpret_cast<Il2CppObject **>(reinterpret_cast<char *>(array) + sizeof(_Il2CppArray));
}
static bool Fixed(MethodInfo *method, void *object, double &value, void **args = nullptr) {
    int64_t raw;
    if (!Value(method, object, raw, args)) return false;
    value = static_cast<double>(raw) / 4294967296.0;
    return true;
}
#include "attack_range_editor.h"
static bool ReadDetails(Il2CppObject *unit, Details &d) {
    auto *attributes = Call(attributesGetter, unit);
    int max = 0, def = 2, res = 3, atk = 1, block = 5;
    void *maxArgs[] = {&max}, *defArgs[] = {&def}, *resArgs[] = {&res}, *atkArgs[] = {&atk}, *blockArgs[] = {&block};
    auto *actualBlockGetter = ir::Api().il2cpp_object_get_virtual_method(unit, blockGetter);
    return attributes && Fixed(hpGetter, unit, d.hp) && Fixed(maxHpGetter, unit, d.maxHp) &&
        Fixed(defGetter, unit, d.def) && Fixed(resGetter, unit, d.resistance) &&
        Fixed(rawGetter, attributes, d.rawMaxHp, maxArgs) && Fixed(rawGetter, attributes, d.rawDef, defArgs) &&
        Fixed(rawGetter, attributes, d.rawResistance, resArgs) &&
        Fixed(attackGetter, unit, d.attack) && actualBlockGetter && Value(actualBlockGetter, unit, d.block) &&
        Fixed(rawGetter, attributes, d.rawAttack, atkArgs) && Fixed(rawGetter, attributes, d.rawBlock, blockArgs) &&
        Value(mapGetter, unit, d.map) && Value(heightGetter, unit, d.height);
}
static bool Apply(Il2CppObject *unit, const Edit &edit, Il2CppObject *battle, bool enemyBody) {
    bool ok = false;
    if (edit.kind == CustomRange || edit.kind == RestoreRange) {
        int faction;
        if (enemyBody || !Value(sideGetter, unit, faction) || faction != 1) return false;
        return range_editor::Apply(unit, edit.uid, edit.rangeMode, edit.range, edit.kind == RestoreRange);
    }
    if (edit.kind == MakeAlly) {
        int faction;
        if (!enemyBody || !Value(sideGetter, unit, faction) || faction != 2) return false;
        int ally = 1;
        void *args[] = {&ally};
        auto *method = ir::Api().il2cpp_object_get_virtual_method(unit, switchSide);
        Call(method, unit, args, &ok);
        return ok && Value(sideGetter, unit, faction) && faction == ally;
    }
    if (edit.kind == Attack || edit.kind == Block) {
        int faction;
        if (enemyBody || !Value(sideGetter, unit, faction) || faction != 1) return false;
        if (edit.kind == Block && (edit.value != floor(edit.value) || edit.value > 100000)) return false;
    }
    if (edit.kind == Move || edit.kind == MoveClick) {
        float height;
        if (!std::isfinite(edit.map.x) || !std::isfinite(edit.map.y) ||
            fabsf(edit.map.x) > 10000 || fabsf(edit.map.y) > 10000 || !Value(heightGetter, unit, height)) return false;
        Vec2 map = edit.map;
        if (edit.kind == MoveClick) {
            int width, screenH;
            auto *mapObject = Call(battleMap, battle);
            if (!mapObject || !Value(screenWidth, nullptr, width) || !Value(screenHeight, nullptr, screenH)) return false;
            Vec2 screen = {map.x * width, map.y * screenH};
            void *args[] = {&screen, &map};
            if (!Call(tileAtScreen, mapObject, args)) return false;
        }
        void *args[] = {&map, &height};
        Call(moveTo, unit, args, &ok);
        return ok;
    }
    double value = edit.value;
    if (!std::isfinite(value) || value < 0 || value > 100000000 || (edit.kind == MaxHp && value < 1)) return false;
    if (edit.kind == Hp) {
        double maximum;
        if (!Fixed(maxHpGetter, unit, maximum)) return false;
        if (value > maximum) value = maximum;
    }
    int64_t fixed = static_cast<int64_t>(value * 4294967296.0);
    if (edit.kind == Hp) {
        void *args[] = {&fixed}; Call(setHp, unit, args, &ok);
    } else {
        auto *attributes = Call(attributesGetter, unit);
        if (!attributes) return false;
        int type;
        switch (edit.kind) {
        case MaxHp: type = 0; break;
        case Attack: type = 1; break;
        case Defense: type = 2; break;
        case Resistance: type = 3; break;
        case Block: type = 5; break;
        default: return false;
        }
        bool refresh = true;
        void *args[] = {&type, &fixed, &refresh}; Call(overwrite, attributes, args, &ok);
        if (ok && edit.kind == MaxHp) {
            double hp, maximum;
            if (Fixed(hpGetter, unit, hp) && Fixed(maxHpGetter, unit, maximum) && hp > maximum) {
                int64_t clamped = static_cast<int64_t>(maximum * 4294967296.0);
                void *hpArgs[] = {&clamped}; Call(setHp, unit, hpArgs, &ok);
            }
        }
    }
    return ok;
}
static void Post(EditKind kind, uint32_t uid, double value, Vec2 map = {}) {
    AcquireSRWLockExclusive(&lock);
    if (queueCount < 16) {
        auto &edit = queue[queueCount++]; edit = {}; edit.kind = kind; edit.uid = uid; edit.value = value; edit.map = map;
        snprintf(editStatus, sizeof(editStatus), "已排队，等待游戏线程执行");
    } else snprintf(editStatus, sizeof(editStatus), "请求队列已满，请稍后重试");
    ReleaseSRWLockExclusive(&lock);
}
static void PostRange(uint32_t uid, int mode, const attack_range::Shape &shape, bool restore) {
    AcquireSRWLockExclusive(&lock);
    if (queueCount < 16) {
        auto &edit = queue[queueCount++]; edit = {};
        edit.kind = restore ? RestoreRange : CustomRange; edit.uid = uid; edit.rangeMode = mode; edit.range = shape;
        snprintf(editStatus, sizeof(editStatus), "攻击范围修改已排队，等待游戏线程执行");
    } else snprintf(editStatus, sizeof(editStatus), "请求队列已满，请稍后重试");
    ReleaseSRWLockExclusive(&lock);
}
static void RangePanel(const Details &d) {
    if (!ImGui::CollapsingHeader("自定义攻击范围", ImGuiTreeNodeFlags_DefaultOpen)) return;
    if (!range_editor::ready) { ImGui::TextWrapped("范围接口不可用，查看 [range] 日志。"); return; }
    const auto &view = d.range;
    static attack_range::Shape draft = {};
    static uint32_t draftUid;
    static int draftMode = -1;
    static int center[2] = {}, rectangle[4] = {0, 2, -1, 1};
    static char text[24576], message[160];
    if (draftUid != d.uid || draftMode != view.mode) {
        draftUid = d.uid; draftMode = view.mode; draft = view.valid ? view.shape : attack_range::Shape{};
        text[0] = message[0] = 0;
    }
    ImGui::TextWrapped("当前模式 %d / 范围 ID：%s", view.mode, view.id[0] ? view.id : "未读取到");
    ImGui::TextWrapped("按格子切换是否覆盖。O 是干员原点；row/col 为标准朝向的相对坐标，实际范围由游戏按干员朝向旋转。");
    if (ImGui::Button("读取当前范围") && view.valid) { draft = view.shape; message[0] = 0; }
    ImGui::SameLine(); if (ImGui::Button("清空草稿")) draft = {};
    ImGui::InputInt2("编辑视图中心 row/col", center);
    for (int &v : center) { if (v < -1018) v = -1018; if (v > 1018) v = 1018; }
    // Only a window onto the draft; moving the view never removes off-screen cells.
    if (ImGui::BeginChild("range_grid", ImVec2(0, 310), ImGuiChildFlags_Border)) {
        for (int r = center[0]+6; r >= center[0]-6; --r) {
            for (int c = center[1]-6; c <= center[1]+6; ++c) {
                if (c != center[1]-6) ImGui::SameLine(0, 2);
                ImGui::PushID(r); ImGui::PushID(c);
                bool inside = attack_range::Index(draft, r, c) >= 0;
                ImGui::PushStyleColor(ImGuiCol_Button, inside ? IM_COL32(30,140,210,255) : IM_COL32(45,50,60,255));
                if (ImGui::Button(r == 0 && c == 0 ? "O" : " ", ImVec2(19,19))) {
                    int index = attack_range::Index(draft, r, c);
                    if (index >= 0) draft.cells[index] = draft.cells[--draft.count];
                    else if (!attack_range::Add(draft, r, c)) snprintf(message, sizeof(message), "最多覆盖 1024 格");
                }
                ImGui::PopStyleColor();
                if (ImGui::IsItemHovered()) ImGui::SetTooltip("row=%d, col=%d", r, c);
                ImGui::PopID(); ImGui::PopID();
            }
        }
    }
    ImGui::EndChild();
    ImGui::InputInt4("矩形 minRow/maxRow/minCol/maxCol", rectangle);
    if (ImGui::Button("生成矩形草稿")) {
        if (!attack_range::Rectangle(draft, rectangle[0], rectangle[1], rectangle[2], rectangle[3]))
            snprintf(message, sizeof(message), "矩形无效：最多 1024 格，坐标限 ±1024");
        else message[0] = 0;
    }
    if (ImGui::TreeNode("坐标列表（自由形状）")) {
        if (ImGui::Button("草稿导出到文本")) {
            size_t used = 0;
            for (int i = 0; i < draft.count; ++i) {
                const auto &cell = draft.cells[i];
                int n = snprintf(text+used, sizeof(text)-used, "%d,%d\n", cell.row, cell.col);
                if (n <= 0 || static_cast<size_t>(n) >= sizeof(text)-used) break;
                used += n;
            }
            if (!draft.count) text[0] = 0;
        }
        ImGui::InputTextMultiline("##range_coords", text, sizeof(text), ImVec2(-1,110));
        ImGui::TextDisabled("每行 row,col；也可用分号分隔。重复格子自动去重。");
        if (ImGui::Button("文本载入草稿")) {
            snprintf(message, sizeof(message), "%s", attack_range::Parse(text, draft) ? "已载入草稿" : "坐标格式错误或超过限制，草稿未改变");
        }
        ImGui::TreePop();
    }
    ImGui::Text("草稿覆盖 %d 格（至少 1 格，最多 1024 格）", draft.count);
    if (message[0]) ImGui::TextWrapped("%s", message);
    ImGui::BeginDisabled(!attack_range::Valid(draft) || !view.valid);
    if (ImGui::Button("应用自定义范围")) PostRange(d.uid, view.mode, draft, false);
    ImGui::EndDisabled(); ImGui::SameLine();
    ImGui::BeginDisabled(!view.canRestore);
    if (ImGui::Button("恢复修改前范围")) PostRange(d.uid, view.mode, {}, true);
    ImGui::EndDisabled();
    ImGui::TextWrapped("只修改此干员当前模式。技能切换模式后可另行设置；切换模式时未执行的请求会拒绝。专用全图、弹射等技能仍可能使用自己的选敌规则。");
}
static void Sample(Il2CppObject *battle) {
    Snapshot next = {};
    next.tick = GetTickCount64();
    Edit edits[16]; int editCount; uint32_t selected;
    AcquireSRWLockExclusive(&lock);
    editCount = queueCount; memcpy(edits, queue, editCount * sizeof(Edit)); queueCount = 0;
    selected = selectedUid;
    ReleaseSRWLockExclusive(&lock);
    bool handled[16] = {}, success[16] = {};
    auto *cameras = Find(cameraClass);
    if (cameras && cameras->max_length) {
        auto *camera = Call(cameraGetter, Items(cameras)[0]);
        for (int side = 0; side < 2; ++side) {
        auto *enemies = camera ? Find(side ? characterClass : enemyClass) : nullptr;
        if (enemies) for (uintptr_t i = 0; i < enemies->max_length; ++i) {
            auto *enemy = Items(enemies)[i];
            bool living = false;
            Vec3 world = {};
            if (!enemy || !Value(alive, enemy, living) || !living || !Value(position, enemy, world)) continue;
            int faction;
            if (!Value(sideGetter, enemy, faction)) continue;
            Marker marker = {};
            marker.enemyBody = side == 0;
            if (!Value(uidGetter, enemy, marker.uid) || !marker.uid) continue;
            if (side) range_editor::Seen(marker.uid);
            if (side && faction != 1) continue;
            for (int e = 0; e < editCount; ++e) if (!handled[e] && edits[e].uid == marker.uid) {
                handled[e] = true; success[e] = Apply(enemy, edits[e], battle, marker.enemyBody);
            }
            if (!Value(sideGetter, enemy, faction)) continue;
            marker.friendly = faction == 1;
            if (marker.enemyBody)
                marker.hpValid = Fixed(hpGetter, enemy, marker.hp) && Fixed(maxHpGetter, enemy, marker.maxHp);
            auto *id = reinterpret_cast<Il2CppString *>(Call(identifier, enemy));
            if (id) {
                int len = ir::Api().il2cpp_string_length(id);
                auto *chars = ir::Api().il2cpp_string_chars(id);
                int bytes = WideCharToMultiByte(CP_UTF8, 0, reinterpret_cast<const wchar_t *>(chars),
                    len, marker.label, sizeof(marker.label)-1, nullptr, nullptr);
                if (bytes > 0) marker.label[bytes] = 0;
            }
            if (!marker.label[0]) snprintf(marker.label, sizeof(marker.label), "%s", side ? "Operator" : "Enemy");
            if (selected == marker.uid) {
                auto &d = next.detail; d.uid = marker.uid; d.friendly = marker.friendly; d.enemyBody = marker.enemyBody;
                memcpy(d.label, marker.label, sizeof(d.label)); d.valid = ReadDetails(enemy, d);
                if (side) range_editor::Read(enemy, marker.uid, d.range);
            }
            void *args[] = {&world};
            if (!Value(viewport, camera, marker.foot, args)) continue;
            // VisualObject uses Unity world coordinates; +Y is the displayed height.
            world.y += 0.9f;
            if (!Value(viewport, camera, marker.head, args)) continue;
            if (!std::isfinite(marker.foot.x) || !std::isfinite(marker.foot.y) ||
                !std::isfinite(marker.head.x) || !std::isfinite(marker.head.y) ||
                !std::isfinite(marker.foot.z) || !std::isfinite(marker.head.z) ||
                marker.foot.z <= 0 || marker.head.z <= 0 ||
                marker.foot.x < 0 || marker.foot.x > 1 || marker.foot.y < 0 || marker.foot.y > 1) continue;
            if (next.count < 512) next.markers[next.count++] = marker;
        }
        if (side && enemies) range_editor::Sweep();
        }
    }
    AcquireSRWLockExclusive(&lock);
    snapshot = next;
    for (int e = 0; e < editCount; ++e)
        snprintf(editStatus, sizeof(editStatus), "UID %u：%s", edits[e].uid,
            !handled[e] ? "目标已失效，未执行" : success[e] ? "修改已执行（以实时值为准）" : "修改失败，检查输入及异常计数");
    ReleaseSRWLockExclusive(&lock);
}
static void Update(Il2CppObject *self, const MethodInfo *method) {
    InterlockedIncrement(&active);
    AcquireSRWLockShared(&updateLock);
    if (InterlockedCompareExchange(&stopping, 0, 0)) {
        reinterpret_cast<UpdateFn>(updateTarget)(self, method);
        ReleaseSRWLockShared(&updateLock);
        InterlockedDecrement(&active);
        return;
    }
    originalUpdate(self, method);
    const auto now = GetTickCount64();
    if (!InterlockedCompareExchange(&stopping, 0, 0) &&
        InterlockedCompareExchange(&enabled, 0, 0) && now - lastSample >= 100) {
        lastSample = now;
        Sample(self);
    }
    ReleaseSRWLockShared(&updateLock);
    InterlockedDecrement(&active);
}
static void Draw() {
    if (!InterlockedCompareExchange(&enabled, 0, 0)) return;
    Snapshot copy;
    AcquireSRWLockShared(&lock);
    copy = snapshot;
    ReleaseSRWLockShared(&lock);
    if (!copy.tick || GetTickCount64() - copy.tick > 500) return;
    auto *draw = ImGui::GetBackgroundDrawList();
    const auto size = ImGui::GetIO().DisplaySize;
    uint32_t selected;
    AcquireSRWLockShared(&lock); selected = selectedUid; ReleaseSRWLockShared(&lock);
    uint32_t hit = 0; float best = 1e20f;
    const auto mouse = ImGui::GetIO().MousePos;
    for (int i = 0; i < copy.count; ++i) {
        const auto &m = copy.markers[i];
        const ImU32 color = m.uid == selected ? IM_COL32(255,220,60,255) :
            m.friendly ? IM_COL32(70,220,150,230) : IM_COL32(255,90,70,230);
        const ImVec2 foot(m.foot.x * size.x, (1-m.foot.y) * size.y);
        const ImVec2 head(m.head.x * size.x, (1-m.head.y) * size.y);
        float height = fabsf(foot.y-head.y);
        if (height < 12) height = 12;
        const float halfWidth = height * 0.28f;
        const float dx = mouse.x-foot.x, dy = mouse.y-(foot.y-height*0.5f);
        if (fabsf(dx) <= halfWidth+8 && mouse.y >= foot.y-height-8 && mouse.y <= foot.y+8 && dx*dx+dy*dy < best) {
            hit = m.uid; best = dx*dx+dy*dy;
        }
        if (boxes) draw->AddRect(ImVec2(foot.x-halfWidth, foot.y-height),
            ImVec2(foot.x+halfWidth, foot.y), color, 2, 0, 1.5f);
        draw->AddCircle(foot, 4, color, 12, 1.5f);
        if (labels) {
            ImVec2 at(foot.x-ImGui::CalcTextSize(m.label).x/2, foot.y-height-18);
            draw->AddText(ImVec2(at.x+1, at.y+1), IM_COL32(0,0,0,255), m.label);
            draw->AddText(at, color, m.label);
        }
        if (healthLabels && m.enemyBody && m.hpValid) {
            char text[96];
            snprintf(text, sizeof(text), "HP %.0f / %.0f", m.hp, m.maxHp);
            const auto extent = ImGui::CalcTextSize(text);
            const ImVec2 at(foot.x-extent.x*0.5f, foot.y+8);
            draw->AddRectFilled(ImVec2(at.x-3, at.y-1), ImVec2(at.x+extent.x+3, at.y+extent.y+1),
                IM_COL32(0,0,0,180), 2);
            draw->AddText(at, IM_COL32(255,255,255,255), text);
        }
    }
    if (pickingDestination && selected && ImGui::IsMouseClicked(ImGuiMouseButton_Left) &&
        !ImGui::IsWindowHovered(ImGuiHoveredFlags_AnyWindow)) {
        if (copy.detail.valid && copy.detail.uid == selected && size.x > 0 && size.y > 0)
            Post(MoveClick, selected, 0, {mouse.x / size.x, 1-mouse.y / size.y});
        pickingDestination = false;
    } else if (!pickingDestination && hit && ImGui::IsMouseClicked(ImGuiMouseButton_Left) && !ImGui::IsWindowHovered(ImGuiHoveredFlags_AnyWindow)) {
        AcquireSRWLockExclusive(&lock); selectedUid = hit; ReleaseSRWLockExclusive(&lock);
        focusTab = true;
        if (!UiPanelVisible()) UiTogglePanel();
    }
}
static void Ready() {
    auto &api = ir::Api();
    if (!api.il2cpp_runtime_invoke || !api.il2cpp_object_unbox || !api.il2cpp_class_get_parent ||
        !api.il2cpp_class_get_type || !api.il2cpp_type_get_object ||
        !api.il2cpp_string_length || !api.il2cpp_string_chars) return;
    enemyClass = FindClass("Torappu.Battle", "Enemy");
    cameraClass = FindClass("Torappu.Battle", "CameraController");
    characterClass = FindClass("Torappu.Battle", "Character");
    auto *entity = FindClass("Torappu.Battle", "Entity");
    auto *visual = FindClass("Torappu.Battle", "VisualObject");
    auto *attributes = FindClass("Torappu.Battle", "Attributes");
    switchSide = Method(entity, "SwitchSide", 1);
    attackGetter = Method(entity, "get_atk", 0); blockGetter = Method(entity, "get_blockCnt", 0);
    battleMap = Method(FindClass("Torappu.Battle", "BattleController"), "get_map", 0);
    tileAtScreen = Method(FindClass("Torappu.Battle", "Map"), "GetTileByScreenPos", 2);
    auto *screen = FindClass("UnityEngine", "Screen");
    screenWidth = Method(screen, "get_width", 0); screenHeight = Method(screen, "get_height", 0);
    sideGetter = Method(enemyClass, "get_side", 0);
    uidGetter = Method(enemyClass, "get_instanceUid", 0);
    hpGetter = Method(entity, "get_hp", 0); maxHpGetter = Method(entity, "get_maxHp", 0);
    defGetter = Method(entity, "get_def", 0); resGetter = Method(entity, "get_magicResistance", 0);
    attributesGetter = Method(entity, "get_attributes", 0);
    rawGetter = Method(attributes, "GetRawValue", 1); overwrite = Method(attributes, "OverwriteRawData", 3);
    setHp = Method(entity, "SetHpDirectly", 1);
    mapGetter = Method(visual, "get_mapPosition", 0); heightGetter = Method(visual, "get_height", 0);
    moveTo = Method(visual, "SetPositionWithHeight", 2);
    findObjects = Method(FindClass("UnityEngine", "Object"), "FindObjectsOfType", 2);
    cameraGetter = Method(cameraClass, "get_camera", 0);
    viewport = Method(FindClass("UnityEngine", "Camera"), "WorldToViewportPoint", 1);
    position = Method(enemyClass, "get_worldPosition", 0);
    alive = Method(enemyClass, "get_isAlive", 0);
    identifier = Method(enemyClass, "get_id", 0);
    if (!enemyClass || !cameraClass || !characterClass || !findObjects || !cameraGetter || !viewport || !position || !alive || !identifier ||
        !uidGetter || !hpGetter || !maxHpGetter || !defGetter || !resGetter || !attributesGetter || !rawGetter || !overwrite ||
        !setHp || !mapGetter || !heightGetter || !moveTo || !battleMap || !tileAtScreen || !screenWidth || !screenHeight || !sideGetter ||
        !switchSide || !attackGetter || !blockGetter || !api.il2cpp_object_get_virtual_method) {
        Log("[enemy] Required metadata missing; overlay disabled."); return;
    }
    range_editor::Init();
    updateTarget = il2cpp::hook::ResolveMethod("Torappu.Battle.BattleController", "Update", 0);
    AcquireSRWLockExclusive(&updateLock);
    if (updateTarget) originalUpdate = reinterpret_cast<UpdateFn>(il2cpp::hook::Detour(updateTarget, reinterpret_cast<void *>(Update)));
    ReleaseSRWLockExclusive(&updateLock);
    if (originalUpdate) UiSetOverlayDrawHook(Draw);
    Log("[enemy] Battle Update hook: %s", originalUpdate ? "ready" : "failed");
}
static void Panel() {
    const auto flags = focusTab ? ImGuiTabItemFlags_SetSelected : ImGuiTabItemFlags_None;
    focusTab = false;
    if (!ImGui::BeginTabItem("敌人绘制", nullptr, flags)) return;
    bool on = InterlockedCompareExchange(&enabled, 0, 0) != 0;
    if (ImGui::Checkbox("开启单位绘制与编辑", &on)) InterlockedExchange(&enabled, on ? 1 : 0);
    ImGui::Checkbox("边框", &boxes); ImGui::SameLine(); ImGui::Checkbox("敌人 ID", &labels);
    ImGui::Checkbox("敌人脚下实时生命值", &healthLabels);
    int count; ULONGLONG tick;
    AcquireSRWLockShared(&lock); count = snapshot.count; tick = snapshot.tick; ReleaseSRWLockShared(&lock);
    ImGui::Text("初始化：%s", originalUpdate ? "就绪" : "失败（查看日志）");
    ImGui::Text("屏幕内单位：%d", tick && GetTickCount64()-tick <= 500 ? count : 0);
    ImGui::Text("托管调用异常：%ld", static_cast<long>(InterlockedCompareExchange(&failures, 0, 0)));
    ImGui::TextDisabled("每 100ms 采集；离开战斗后自动清除标记。边框为估算尺寸。");
    ImGui::TextWrapped("左键点击单位边框查看属性。红色为敌方，绿色为友方，黄色为选中单位。也可从下方列表选择。");
    Snapshot copy; char status[180]; uint32_t selected;
    AcquireSRWLockShared(&lock); copy = snapshot; selected = selectedUid;
    memcpy(status, editStatus, sizeof(status)); ReleaseSRWLockShared(&lock);
    bool fresh = copy.tick && GetTickCount64()-copy.tick <= 500;
    if (ImGui::BeginCombo("选择单位", fresh && copy.detail.valid ? copy.detail.label : "点击单位或展开列表")) {
        if (fresh) for (int i = 0; i < copy.count; ++i) {
            const auto &m = copy.markers[i]; char text[220];
            snprintf(text, sizeof(text), "%s %s [UID %u]", UnitKind(m.enemyBody, m.friendly), m.label, m.uid);
            if (ImGui::Selectable(text, selected == m.uid)) {
                AcquireSRWLockExclusive(&lock); selectedUid = m.uid; ReleaseSRWLockExclusive(&lock);
            }
        }
        ImGui::EndCombo();
    }
    const auto &d = copy.detail;
    if (fresh && d.valid && d.uid == selected) {
        ImGui::Separator();
        ImGui::Text("%s %s / UID %u", UnitKind(d.enemyBody, d.friendly), d.label, d.uid);
        ImGui::Text("实时生命：%.2f / %.2f", d.hp, d.maxHp);
        ImGui::Text("实时防御（物抗）：%.2f    法抗：%.2f", d.def, d.resistance);
        if (!d.enemyBody && d.friendly) ImGui::Text("实时攻击力：%.2f    阻挡数：%d", d.attack, d.block);
        ImGui::Text("地图坐标：%.3f, %.3f", d.map.x, d.map.y);
        static uint32_t editingUid;
        static double hpInput, maxInput, defInput, resInput, attackInput;
        static int blockInput;
        static float mapInput[2];
        if (editingUid != d.uid) {
            editingUid = d.uid; hpInput = d.hp; maxInput = d.rawMaxHp;
            defInput = d.rawDef; resInput = d.rawResistance; mapInput[0] = d.map.x; mapInput[1] = d.map.y;
            attackInput = d.rawAttack; blockInput = static_cast<int>(d.rawBlock);
        }
        if (ImGui::Button("从当前值重新填入")) {
            hpInput = d.hp; maxInput = d.rawMaxHp; defInput = d.rawDef; resInput = d.rawResistance;
            mapInput[0] = d.map.x; mapInput[1] = d.map.y;
            attackInput = d.rawAttack; blockInput = static_cast<int>(d.rawBlock);
        }
        ImGui::BeginDisabled(!on);
        ImGui::InputDouble("生命值", &hpInput, 1, 100, "%.2f"); ImGui::SameLine();
        if (ImGui::Button("应用生命")) Post(Hp, d.uid, hpInput);
        ImGui::InputDouble("基础最大生命", &maxInput, 1, 100, "%.2f"); ImGui::SameLine();
        if (ImGui::Button("应用上限")) Post(MaxHp, d.uid, maxInput);
        ImGui::InputDouble("基础防御", &defInput, 1, 100, "%.2f"); ImGui::SameLine();
        if (ImGui::Button("应用防御")) Post(Defense, d.uid, defInput);
        ImGui::InputDouble("基础法抗", &resInput, 1, 10, "%.2f"); ImGui::SameLine();
        if (ImGui::Button("应用法抗")) Post(Resistance, d.uid, resInput);
        if (d.enemyBody) {
            ImGui::BeginDisabled(d.friendly);
            if (ImGui::Button("将敌人转变为友方")) Post(MakeAlly, d.uid, 0);
            ImGui::EndDisabled();
            if (d.friendly) ImGui::TextDisabled("此敌人当前属于友方阵营");
        } else if (d.friendly) {
            ImGui::InputDouble("基础攻击力", &attackInput, 1, 100, "%.2f"); ImGui::SameLine();
            if (ImGui::Button("应用攻击力")) Post(Attack, d.uid, attackInput);
            ImGui::InputInt("基础阻挡数", &blockInput); ImGui::SameLine();
            if (ImGui::Button("应用阻挡数")) Post(Block, d.uid, blockInput);
            RangePanel(d);
        }
        ImGui::InputFloat2("目标地图 X/Y", mapInput, "%.3f"); ImGui::SameLine();
        if (ImGui::Button("移动到坐标")) Post(Move, d.uid, 0, {mapInput[0], mapInput[1]});
        if (ImGui::Button(pickingDestination ? "取消地图选点" : "在地图上点击移动目标")) pickingDestination = !pickingDestination;
        if (pickingDestination) ImGui::TextWrapped("请在面板外左键点击目标地块；再次按按钮取消。");
        ImGui::EndDisabled();
        ImGui::TextWrapped("属性修改的是基础值，技能与增益仍会影响实时值。生命值限制在当前上限以内。移动后敌人会继续原有 AI 路线；干员占格与攻击范围需游戏内验证。");
    } else if (selected) ImGui::TextWrapped("等待选中单位数据；死亡、撤退或切关后不可编辑。");
    ImGui::TextWrapped("操作状态：%s", status);
    ImGui::EndTabItem();
}
static void Shutdown() {
    InterlockedExchange(&enabled, 0);
    AcquireSRWLockExclusive(&updateLock);
    InterlockedExchange(&stopping, 1);
    if (originalUpdate) il2cpp::hook::RemoveDetour(updateTarget);
    ReleaseSRWLockExclusive(&updateLock);
    // main framework restores the remaining hooks before releasing the DLL.
    while (InterlockedCompareExchange(&active, 0, 0)) Sleep(1);
    range_editor::Shutdown();
}
} // namespace enemy_overlay
