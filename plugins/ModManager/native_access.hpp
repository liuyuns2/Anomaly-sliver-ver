#pragma once
#include <backlane/sdk/profile.hpp>
#include <Windows.h>
#include <array>
#include <span>
#include <string>
#include <vector>

namespace mod_manager {
using Handle = BacklaneGenerationHandleV1;
// All addresses come from a profile-validated registry and serial-bearing SDK handles.
// UObject garbage-collection flags are never changed.
class NativeAccess {
    friend class VehicleTemplates;
    friend class WorldReload;
    friend class VisualReload;
    struct Layout {
        uint32_t ObjectClass{}, ObjectName{}, ObjectIndex{}, ObjectOuter{}, ObjectFlags{}, StructSuper{}, StructProperties{};
        uint32_t PropertyName{}, PropertyNext{}, PropertyClass{}, FieldClassName{}, PropertyOffset{}, PropertySize{}, PropertyDim{}, ObjectPropertyClass{}, ClassPropertyMetaClass{}, StructPropertyType{};
        uint32_t FunctionCount{}, FunctionSize{}, FunctionReturn{}, RegistryCount{}, RegistryItems{}, ChunkSize{}, ItemStride{}, ItemSerial{}, RegistrySubtract{};
        uint32_t PoolOffset{}, PoolElementStride{};
        uint32_t TemplateActors{}, TemplateActorStride{}, TemplateActorReferences{}, TemplateMap{}, TemplateStride{}, TemplateValue{}, TemplateController{}, SharedReferences{};
        uint32_t TemplateFragments{}, FragmentValueStride{}, RepresentationSize{}, RepresentationHigh{}, RepresentationLow{}, RepresentationVisual{};
        uint32_t RepresentationManager{}, ManagerArchetypes{}, ArchetypeFragments{}, ArchetypeFragmentData{}, ArchetypeFragmentCount{}, ArchetypeChunks{}, ArchetypeCapacity{};
        uint32_t FragmentConfigStride{}, FragmentConfigOffset{}, MassChunkStride{}, MassChunkBytes{}, MassChunkCount{}, StructSize{};
        uint32_t ManagerConstShared{}, SharedHash{}, SharedTypes{}, SharedTypeStride{}, SharedHashStride{}, SharedMemoryData{};
        uint32_t SharedTypeInstances{}, SharedHashIndex{}, SharedValueController{};
        uint32_t SimulationSize{}, SimulationClass{}, StructAlignment{};
        uint32_t TrafficSubsystemSize{}, PhysicsTemplates{}, PhysicsTemplateClass{};
        uint32_t VisualizationComponent{}, VisualInfos{}, VisualFree{}, VisualComponentMap{}, VisualShared{}, VisualSharedMap{}, VisualDirty{}, VisualSharedFree{}, VisualMeshMap{}, VisualPending{}, VisualSize{};
        uint32_t VisualInfoSize{}, VisualDesc{}, VisualDescSize{}, VisualMeshes{}, VisualComponents{}, VisualRanges{}, VisualMeshSize{}, VisualMeshObject{};
        uint32_t VisualMapStride{}, VisualMapValue{}, VisualMapNext{}, VisualMapBucket{}, VisualMeshMapKey{};
        uint32_t VisualSharedSize{}, VisualSharedTransform{}, VisualSharedUpdates{}, VisualSharedRemoves{}, VisualSharedKey{}, VisualSharedReferences{}, VisualSharedInnerMap{};
    } l;
    // Borrowed, single-element TSet input to the native pool-release call. The engine only
    // reads this input; its layout is checked against Profile before enabling the operation.
    struct ClassElement { uintptr_t object{}; int32_t next{-1}, hash{}; };
    struct ClassSet {
        uintptr_t data{};
        int32_t count{1}, capacity{1};
        std::array<uint32_t, 4> bits{1};
        uintptr_t indirect_bits{};
        int32_t bit_count{1}, bit_capacity{128}, first_free{-1}, free_count{};
        int32_t hash{}, padding{};
        uintptr_t indirect_hash{};
        int32_t hash_count{1}, padding2{};
    };
    struct Parameter {
        std::string_view name, type;
        uint16_t offset{}, size{};
        std::string_view object_type;
        std::string_view struct_type;
        std::string_view class_type;
    };
    backlane::sdk::ProfileSnapshot profile;
    const BacklaneCoreServiceV1* core{};
    const BacklaneUe5NamesServiceV1* names{};
    const BacklaneUe5ObjectsServiceV1* objects{};
    const BacklaneUe5ProcessEventServiceV1* events{};
    uintptr_t registry{}, release_pooled{}, remove_template{}, release_template{}, remove_shared_hash{}, destroy_struct{};
    uintptr_t initialize_struct{}, remove_visual_hash{}, destroy_visual_shared{}, initialize_instance_map{}, grow_array{};
    bool ready{}, reflection_valid{};

    template<class T> bool Read(uintptr_t at, T& out) const {
        return at > 65536 && core->read_memory(core->user, at,
            {reinterpret_cast<uint8_t*>(&out), sizeof(out)}).code == 0;
    }
    std::string Name(uintptr_t at) const {
        struct NameValue { uint32_t index, number; } value{};
        std::array<char, 512> text{}; size_t size = text.size();
        if (!Read(at, value) || names->resolve_utf8(names->user, value.index, text.data(), &size).code ||
            size == 0 || size > text.size() || text[size - 1] != 0) return {};
        auto result = std::string(text.data());
        if (value.number) result += "_" + std::to_string(value.number - 1);
        return result;
    }
    uintptr_t Resolve(Handle handle) const {
        BacklaneUe5ObjectSnapshotV1 snapshot{sizeof(snapshot)};
        if (!ready || !handle.id || objects->snapshot_by_handle(objects->user, handle, &snapshot).code) return 0;
        const auto index = BACKLANE_UE5_OBJECT_HANDLE_INDEX(handle);
        uintptr_t chunks{}, chunk{}, object{}; uint32_t count{}, serial{}, actual{}, flags{};
        if (!Read(registry + l.RegistryCount, count) || index >= count || count > 16 * 1024 * 1024 ||
            !Read(registry + l.RegistryItems, chunks) || !Read(chunks + sizeof(uintptr_t) * (index / l.ChunkSize), chunk)) return 0;
        const auto item = chunk + uint64_t(l.ItemStride) * (index % l.ChunkSize);
        if (!Read(item, object) || !Read(item + l.ItemSerial, serial) || serial != BACKLANE_UE5_OBJECT_HANDLE_SERIAL(handle) ||
            !Read(object + l.ObjectIndex, actual) || actual != index || !Read(object + l.ObjectFlags, flags) ||
            (flags & 0x18000u)) return 0; // RF_BeginDestroyed | RF_FinishDestroyed, UE EObjectFlags contract.
        return object;
    }
    bool IsA(uintptr_t object, uintptr_t required) const {
        uintptr_t cls{};
        if (!required || !Read(object + l.ObjectClass, cls)) return false;
        for (unsigned i = 0; cls && i < 64; ++i) {
            if (cls == required) return true;
            uintptr_t next{};
            if (!Read(cls + l.StructSuper, next) || next == cls) return false;
            cls = next;
        }
        return false;
    }
    Handle Find(std::string_view path) const {
        Handle h{};
        if (objects->find_exact(objects->user, backlane::sdk::StringView(path), &h).code) return {};
        return h;
    }
    // Parameter shapes are C++ call contracts; offsets to UE metadata live only in Profile.
    Handle ValidateFunction(Handle receiver, std::string_view path, uint16_t size,
                          std::span<const Parameter> parameters, uint16_t expected_return = UINT16_MAX) const {
        const auto function = Find(path);
        const auto fn = Resolve(function), object = Resolve(receiver);
        const auto function_class = Resolve(Find("/Script/CoreUObject.Function"));
        uintptr_t owner{}; uint8_t count{}; uint16_t actual_size{}, return_offset{};
        if (!fn || !object || !IsA(fn, function_class) || !Read(fn + l.ObjectOuter, owner) || !IsA(object, owner) ||
            !Read(fn + l.FunctionCount, count) || count != parameters.size() ||
            !Read(fn + l.FunctionSize, actual_size) || actual_size != size ||
            !Read(fn + l.FunctionReturn, return_offset) || return_offset != expected_return) return {};
        uintptr_t field{};
        if (!Read(fn + l.StructProperties, field)) return {};
        for (const auto& parameter : parameters) {
            uintptr_t cls{}, next{}; int32_t offset{}, element{}, dim{};
            if (!field || Name(field + l.PropertyName) != parameter.name || !Read(field + l.PropertyClass, cls) ||
                Name(cls + l.FieldClassName) != parameter.type || !Read(field + l.PropertyOffset, offset) || offset != parameter.offset ||
                !Read(field + l.PropertySize, element) || element != parameter.size || !Read(field + l.PropertyDim, dim) || dim != 1 ||
                !Read(field + l.PropertyNext, next)) return {};
            if (!parameter.object_type.empty()) {
                uintptr_t property_class{};
                if (!Read(field + l.ObjectPropertyClass, property_class) || property_class != Resolve(Find(parameter.object_type))) return {};
            }
            if (!parameter.struct_type.empty()) {
                uintptr_t structure{}; int32_t structure_size{};
                if (!Read(field + l.StructPropertyType, structure) || structure != Resolve(Find(parameter.struct_type)) ||
                    !Read(structure + l.StructSize, structure_size) || structure_size != parameter.size) return {};
            }
            if (!parameter.class_type.empty()) {
                uintptr_t meta_class{};
                if (!Read(field + l.ClassPropertyMetaClass, meta_class) ||
                    meta_class != Resolve(Find(parameter.class_type))) return {};
            }
            field = next;
        }
        return field ? Handle{} : function;
    }
    bool InvokeParameters(Handle receiver, std::string_view path, void* params, uint16_t size,
                          std::span<const Parameter> parameters, uint16_t expected_return = UINT16_MAX) const {
        const auto function = ValidateFunction(receiver, path, size, parameters, expected_return);
        if (!function.id) return false;
        return events->invoke(events->user, receiver, function, params, size).code == 0;
    }
    bool Invoke(Handle receiver, std::string_view path, void* params, uint16_t size,
                std::string_view parameter = {}, std::string_view type = {}, bool returns = false,
                std::string_view object_type = {}) const {
        const Parameter shape{parameter, type, 0, size, object_type};
        return InvokeParameters(receiver, path, params, size, {&shape, size ? 1u : 0u}, returns ? 0 : UINT16_MAX);
    }
    bool Level(Handle actor, uintptr_t& level) const {
        return Invoke(actor, "/Script/Engine.Actor:GetLevel", &level, sizeof(level), "ReturnValue", "ObjectProperty", true,
            "/Script/Engine.Level") && level && IsA(level, Resolve(Find("/Script/Engine.Level")));
    }
    // Resolve local-player handles through validated generic UE reflection. No game service,
    // native game layout, or fallback address is involved.
    BacklaneStatusV1 PlayerHandles(Handle* pawn, Handle* controller) const {
        uintptr_t context{};
        const auto slot = profile.Address("GWorld");
        if (!ready || !slot || !Read(slot, context) || !context ||
            !IsA(context, Resolve(Find("/Script/Engine.World")))) return {BACKLANE_STATUS_V1_UNAVAILABLE};
        const auto receiver = Find("/Script/Engine.Default__GameplayStatics");
        const auto get = [&](const char* function, const char* result_type, Handle* output) {
            if (!output) return true;
            struct Params { uintptr_t context{}; int32_t index{}, padding{}; uintptr_t result{}; } params;
            params.context = context;
            const std::array<Parameter, 3> shape{{
                {"WorldContextObject", "ObjectProperty", offsetof(Params, context), sizeof(uintptr_t), "/Script/CoreUObject.Object"},
                {"PlayerIndex", "IntProperty", offsetof(Params, index), sizeof(int32_t)},
                {"ReturnValue", "ObjectProperty", offsetof(Params, result), sizeof(uintptr_t), result_type}
            }};
            if (!InvokeParameters(receiver, function, &params, sizeof(params), shape, offsetof(Params, result)) || !params.result) return false;
            uint32_t index{};
            BacklaneUe5ObjectSnapshotV1 snapshot{sizeof(snapshot)};
            if (!Read(params.result + l.ObjectIndex, index) || objects->snapshot_at(objects->user, index, &snapshot).code ||
                Resolve(snapshot.handle) != params.result) return false;
            *output = snapshot.handle;
            return true;
        };
        if (!get("/Script/Engine.GameplayStatics:GetPlayerPawn", "/Script/Engine.Pawn", pawn) ||
            !get("/Script/Engine.GameplayStatics:GetPlayerController", "/Script/Engine.PlayerController", controller))
            return {BACKLANE_STATUS_V1_UNAVAILABLE};
        return {BACKLANE_STATUS_V1_OK};
    }
    bool PlayerWorld(Handle& pawn, Handle& controller, Handle& world, std::string& map) const {
        uintptr_t pawn_level{}, controller_level{}, pawn_world{}, controller_world{}, package{}; uint32_t index{};
        BacklaneUe5ObjectSnapshotV1 snapshot{sizeof(snapshot)};
        if (!ready || PlayerHandles( &pawn, &controller).code ||
            !Level(pawn, pawn_level) || !Level(controller, controller_level) ||
            !Read(pawn_level + l.ObjectOuter, pawn_world) || !Read(controller_level + l.ObjectOuter, controller_world) ||
            pawn_world != controller_world || !IsA(pawn_world, Resolve(Find("/Script/Engine.World"))) ||
            !Read(pawn_world + l.ObjectOuter, package) || !IsA(package, Resolve(Find("/Script/CoreUObject.Package"))) ||
            !Read(pawn_world + l.ObjectIndex, index) || objects->snapshot_at(objects->user, index, &snapshot).code ||
            Resolve(snapshot.handle) != pawn_world) return false;
        world = snapshot.handle;
        map = Name(package + l.ObjectName);
        return !map.empty();
    }
    #if 0 // Retired vehicle cleanup helpers.
    uintptr_t WorldSubsystem(std::string_view type) const {
        Handle pawn{}; uintptr_t level{}, world{}, outer{};
        struct Params { uintptr_t context{}, type{}, result{}; } params;
        if (PlayerHandles( &pawn, nullptr).code || !Level(pawn, level) ||
            !Read(level + l.ObjectOuter, world) || !IsA(world, Resolve(Find("/Script/Engine.World")))) return 0;
        params.context = level;
        params.type = Resolve(Find(type));
        if (!params.type) return 0;
        const std::array<Parameter, 3> shape{{
            {"ContextObject", "ObjectProperty", offsetof(Params, context), sizeof(uintptr_t), "/Script/CoreUObject.Object"},
            {"Class", "ClassProperty", offsetof(Params, type), sizeof(uintptr_t), "/Script/CoreUObject.Class"},
            {"ReturnValue", "ObjectProperty", offsetof(Params, result), sizeof(uintptr_t), "/Script/Engine.WorldSubsystem"}
        }};
        if (!InvokeParameters(Find("/Script/Engine.Default__SubsystemBlueprintLibrary"),
                "/Script/Engine.SubsystemBlueprintLibrary:GetWorldSubsystem", &params, sizeof(params), shape, offsetof(Params, result)) ||
            !IsA(params.result, params.type) || !Read(params.result + l.ObjectOuter, outer) || outer != world) return 0;
        return params.result;
    }
    static bool ReleasePoolCall(uintptr_t function, uintptr_t subsystem, const ClassSet& classes) noexcept {
        __try {
            reinterpret_cast<void(__fastcall*)(uintptr_t, const ClassSet*)>(function)(subsystem, &classes);
            return true;
        } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
    }
public:
    static bool MatchesVehicle(std::string_view name, std::string_view tag) {
        const auto at = name.find(tag);
        return at != std::string_view::npos && (at == 0 || name[at - 1] == '_') &&
            (at + tag.size() == name.size() || name[at + tag.size()] == '_');
    }
    #endif
public:
    bool Load(const BacklaneHostApiV1* api) {
        ready = reflection_valid = false;
        registry = 0;
        const backlane::sdk::Host host(api);
        core = host.Query<BacklaneCoreServiceV1>(BACKLANE_CORE_SERVICE_V1_ID).get();
        if (!core || core->struct_size < offsetof(BacklaneCoreServiceV1, read_memory) + sizeof(core->read_memory) || !core->read_memory)
            return false;
        if (!profile.Load(api, "compatibility.profile.json", {"sp", "SilverPalaceClient-Win64-Shipping.exe", ".text", "mod-manager-ue5-v1"},
                {"GWorld", "PhysicsTemplateLookup", "ReleasePooledVehicleClasses", "RemoveEntityTemplate", "ReleaseActorTemplate",
                 "RemoveSharedHash", "DestroyScriptStruct", "RemoveVisualHash", "InitializeScriptStruct",
                 "InitializeInstanceMap", "DestroyVisualShared", "GrowArray"})) return false;
#define FIELD(name) l.name = profile.Value(#name, 65536)
        FIELD(ObjectClass); FIELD(ObjectName); FIELD(ObjectIndex); FIELD(ObjectOuter); FIELD(ObjectFlags); FIELD(StructSuper); FIELD(StructProperties);
        FIELD(PropertyName); FIELD(PropertyNext); FIELD(PropertyClass); FIELD(FieldClassName); FIELD(PropertyOffset); FIELD(PropertySize); FIELD(PropertyDim); FIELD(ObjectPropertyClass); FIELD(ClassPropertyMetaClass);
        FIELD(FunctionCount); FIELD(FunctionSize); FIELD(FunctionReturn); FIELD(RegistryCount); FIELD(RegistryItems); FIELD(ChunkSize); FIELD(ItemStride); FIELD(ItemSerial); FIELD(RegistrySubtract);
        FIELD(StructPropertyType); FIELD(StructSize);
        if (!l.ChunkSize || l.ItemStride < sizeof(uintptr_t) || l.ItemSerial + sizeof(uint32_t) > l.ItemStride ||
            l.ObjectClass % alignof(uintptr_t) || l.StructSuper % alignof(uintptr_t) || l.PropertyNext % alignof(uintptr_t) ||
            l.ClassPropertyMetaClass >= 256 || l.ClassPropertyMetaClass % alignof(uintptr_t)) return false;
        const auto instruction = profile.Address("Objects"); int32_t displacement{};
        // x64 MOV reg, [RIP+rel32] decoding; instruction shape is verified by Profile.
        if (!instruction || !Read(instruction + 3, displacement)) return false;
        registry = static_cast<uintptr_t>(static_cast<intptr_t>(instruction) + 7 + displacement - l.RegistrySubtract);
        reflection_valid = registry != 0;
#if 0 // Legacy vehicle cache eviction is disabled.
        FIELD(PoolOffset); FIELD(PoolElementStride);
        FIELD(TemplateActors); FIELD(TemplateActorStride); FIELD(TemplateActorReferences); FIELD(TemplateMap); FIELD(TemplateStride); FIELD(TemplateValue); FIELD(TemplateController); FIELD(SharedReferences);
        FIELD(TemplateFragments); FIELD(FragmentValueStride); FIELD(RepresentationSize); FIELD(RepresentationHigh); FIELD(RepresentationLow); FIELD(RepresentationVisual);
        FIELD(RepresentationManager); FIELD(ManagerArchetypes); FIELD(ArchetypeFragments); FIELD(ArchetypeFragmentData); FIELD(ArchetypeFragmentCount); FIELD(ArchetypeChunks); FIELD(ArchetypeCapacity);
        FIELD(FragmentConfigStride); FIELD(FragmentConfigOffset); FIELD(MassChunkStride); FIELD(MassChunkBytes); FIELD(MassChunkCount);
        FIELD(ManagerConstShared); FIELD(SharedHash); FIELD(SharedTypes); FIELD(SharedTypeStride); FIELD(SharedHashStride); FIELD(SharedMemoryData);
        FIELD(SharedTypeInstances); FIELD(SharedHashIndex); FIELD(SharedValueController);
        FIELD(SimulationSize); FIELD(SimulationClass); FIELD(StructAlignment);
        FIELD(TrafficSubsystemSize); FIELD(PhysicsTemplates); FIELD(PhysicsTemplateClass);
        FIELD(VisualizationComponent); FIELD(VisualInfos); FIELD(VisualFree); FIELD(VisualComponentMap); FIELD(VisualShared); FIELD(VisualSharedMap); FIELD(VisualDirty); FIELD(VisualSharedFree); FIELD(VisualMeshMap); FIELD(VisualPending); FIELD(VisualSize);
        FIELD(VisualInfoSize); FIELD(VisualDesc); FIELD(VisualDescSize); FIELD(VisualMeshes); FIELD(VisualComponents); FIELD(VisualRanges); FIELD(VisualMeshSize); FIELD(VisualMeshObject);
        FIELD(VisualMapStride); FIELD(VisualMapValue); FIELD(VisualMapNext); FIELD(VisualMapBucket); FIELD(VisualMeshMapKey);
        FIELD(VisualSharedSize); FIELD(VisualSharedTransform); FIELD(VisualSharedUpdates); FIELD(VisualSharedRemoves); FIELD(VisualSharedKey); FIELD(VisualSharedReferences); FIELD(VisualSharedInnerMap);
#undef FIELD
        if (profile.Value("ClassSetSize", 256) != sizeof(ClassSet) ||
            profile.Value("ClassElementStride", 256) != sizeof(ClassElement) ||
            profile.Value("SetDataCount", 256) != offsetof(ClassSet, count) ||
            profile.Value("SetAllocationBits", 256) != offsetof(ClassSet, bits) ||
            profile.Value("SetIndirectBits", 256) != offsetof(ClassSet, indirect_bits) ||
            profile.Value("SetBitCount", 256) != offsetof(ClassSet, bit_count) ||
            profile.Value("SetFreeCount", 256) != offsetof(ClassSet, free_count) ||
            profile.Value("SetHashInline", 256) != offsetof(ClassSet, hash) ||
            profile.Value("SetHashAllocation", 256) != offsetof(ClassSet, indirect_hash) ||
            profile.Value("SetHashCount", 256) != offsetof(ClassSet, hash_count) ||
            l.PoolOffset % alignof(uintptr_t) || l.PoolElementStride < sizeof(ClassElement) || l.PoolElementStride > 256) return false;
        release_pooled = profile.Address("ReleasePooledVehicleClasses");
        remove_template = profile.Address("RemoveEntityTemplate");
        release_template = profile.Address("ReleaseActorTemplate");
        remove_shared_hash = profile.Address("RemoveSharedHash");
        destroy_struct = profile.Address("DestroyScriptStruct");
        initialize_struct = profile.Address("InitializeScriptStruct");
        remove_visual_hash = profile.Address("RemoveVisualHash");
        destroy_visual_shared = profile.Address("DestroyVisualShared");
        initialize_instance_map = profile.Address("InitializeInstanceMap");
        grow_array = profile.Address("GrowArray");
        const auto physics_lookup = profile.Address("PhysicsTemplateLookup");
        int32_t physics_templates{};
        // The validated LEA r13,[rcx+disp32] selects the cache array. Its lookup
        // reads the class from the first pointer-sized field and skips null keys.
        if (!physics_lookup || !Read(physics_lookup + 3, physics_templates) ||
            physics_templates < 0 || static_cast<uint32_t>(physics_templates) != l.PhysicsTemplates ||
            l.PhysicsTemplateClass != 0 || l.PhysicsTemplates % alignof(uintptr_t) ||
            l.PhysicsTemplates + 2 * sizeof(uintptr_t) > l.TrafficSubsystemSize) return false;
        return registry && release_pooled && remove_template && release_template && remove_shared_hash && destroy_struct &&
            initialize_struct && remove_visual_hash && destroy_visual_shared && initialize_instance_map && grow_array &&
            l.VisualInfos % alignof(uintptr_t) == 0 && l.VisualFree == l.VisualInfos + 2 * sizeof(uintptr_t) &&
            l.VisualComponentMap == l.VisualFree + 2 * sizeof(uintptr_t) && l.VisualShared == l.VisualComponentMap + sizeof(ClassSet) &&
            l.VisualSharedMap == l.VisualShared + 2 * sizeof(uintptr_t) && l.VisualDirty == l.VisualSharedMap + sizeof(ClassSet) &&
            l.VisualSharedFree == l.VisualDirty + 4 * sizeof(uintptr_t) && l.VisualMeshMap == l.VisualSharedFree + 2 * sizeof(uintptr_t) &&
            l.VisualPending == l.VisualMeshMap + sizeof(ClassSet) && l.VisualSize == l.VisualPending + 2 * sizeof(uintptr_t) &&
            l.VisualSharedSize <= 1024 && l.VisualSharedSize % 16 == 0 && l.VisualSharedTransform == 0 &&
            l.VisualSharedKey + 2 * sizeof(uint32_t) == l.VisualSharedReferences &&
            l.VisualSharedInnerMap > l.VisualSharedReferences && l.VisualSharedInnerMap < l.VisualSharedSize &&
            l.VisualInfoSize <= 1024 && l.VisualInfoSize % 16 == 0 && l.VisualDesc + l.VisualDescSize == l.VisualComponents &&
            l.VisualRanges == l.VisualComponents + 2 * sizeof(uintptr_t) && l.VisualInfoSize == l.VisualRanges + 2 * sizeof(uintptr_t) &&
            l.VisualMeshSize <= 1024 && l.VisualMeshSize % 16 == 0 && l.VisualMeshObject + sizeof(uintptr_t) <= l.VisualMeshSize &&
            l.ManagerConstShared % alignof(uintptr_t) == 0 && l.SharedHash == 2 * sizeof(uintptr_t) &&
            l.SharedTypes == l.SharedHash + sizeof(ClassSet) && l.SimulationSize <= 1024 &&
            l.SimulationClass + sizeof(uintptr_t) <= l.SimulationSize &&
            l.TemplateActorStride >= sizeof(uintptr_t) + sizeof(uint32_t) && l.TemplateActorStride <= 64 &&
            l.TemplateActorReferences + sizeof(uint32_t) <= l.TemplateActorStride &&
            l.TemplateStride <= 128 && l.TemplateValue + sizeof(uintptr_t) <= l.TemplateStride &&
            l.TemplateController + sizeof(uintptr_t) <= l.TemplateStride && l.SharedReferences < 64 &&
            l.FragmentValueStride == 2 * sizeof(uintptr_t) && l.FragmentConfigStride == 2 * sizeof(uintptr_t) &&
            l.FragmentConfigOffset == sizeof(uintptr_t) && l.RepresentationSize <= 1024 &&
            l.RepresentationHigh + sizeof(int16_t) <= l.RepresentationSize &&
            l.RepresentationLow + sizeof(int16_t) <= l.RepresentationSize &&
            l.RepresentationVisual + sizeof(uint16_t) <= l.RepresentationSize &&
            l.ArchetypeFragmentData > l.ArchetypeFragments &&
            l.ArchetypeFragmentCount == l.ArchetypeFragmentData + sizeof(uintptr_t) &&
            l.MassChunkStride <= 1024 && l.MassChunkBytes + sizeof(uint64_t) <= l.MassChunkStride &&
            l.MassChunkCount + sizeof(int32_t) <= l.MassChunkStride;
#endif
#undef FIELD
        return reflection_valid;
    }
    bool ReflectionAvailable() const { return reflection_valid; }
    // Service publication can lag plugin loading. Retry only these cheap queries, never the
    // profile scan. The caller publishes this object to Game only after all bindings are ready.
    bool BindServices(const BacklaneHostApiV1* api) {
        const backlane::sdk::Host host(api);
        names = host.Query<BacklaneUe5NamesServiceV1>(BACKLANE_UE5_NAMES_SERVICE_V1_ID).get();
        objects = host.Query<BacklaneUe5ObjectsServiceV1>(BACKLANE_UE5_OBJECTS_SERVICE_V1_ID).get();
        events = host.Query<BacklaneUe5ProcessEventServiceV1>(BACKLANE_UE5_PROCESS_EVENT_SERVICE_V1_ID).get();
        return ready = registry && names &&
            names->struct_size >= offsetof(BacklaneUe5NamesServiceV1, resolve_utf8) + sizeof(names->resolve_utf8) && names->resolve_utf8 &&
            objects && objects->struct_size >= sizeof(*objects) && objects->find_exact && objects->snapshot_at && objects->snapshot_by_handle &&
            events && events->struct_size >= sizeof(*events) && events->invoke;
    }
    bool CurrentWorld(Handle& world, std::string& map) const {
        Handle pawn{}, controller{};
        return PlayerWorld(pawn, controller, world, map);
    }

    #if 0 // Retired vehicle destruction/resource release path.

    bool Actor(Handle handle, std::string_view expected_class) {
        const auto object = Resolve(handle); uintptr_t cls{}, level{}, player_level{}, world{}, player_world{}; Handle pawn{}; uint32_t flags{};
        return object && Read(object + l.ObjectFlags, flags) && !(flags & 0x30u) && // CDO / archetype cannot be a world instance.
            Read(object + l.ObjectClass, cls) && Name(cls + l.ObjectName) == expected_class &&
            IsA(object, Resolve(Find("/Script/Engine.Actor"))) &&
            PlayerHandles( &pawn, nullptr).code == 0 &&
            Level(handle, level) && Level(pawn, player_level) &&
            Read(level + l.ObjectOuter, world) && Read(player_level + l.ObjectOuter, player_world) &&
            world == player_world && IsA(world, Resolve(Find("/Script/Engine.World")));
    }

    bool ReleasePools(const std::vector<std::string>& tags) const {
        const auto subsystem = WorldSubsystem("/Script/MassActors.MassActorSpawnerSubsystem");
        ClassSet pool{};
        if (!subsystem || !Read(subsystem + l.PoolOffset, pool) || pool.count < 0 || pool.count > 4096 ||
            pool.capacity < pool.count || pool.bit_count != pool.count || pool.free_count < 0 || pool.free_count > pool.count ||
            (pool.count && !pool.data) || pool.bit_capacity < pool.bit_count ||
            (!pool.indirect_bits && pool.bit_count > sizeof(pool.bits) * 8)) return false;
        const auto class_type = Resolve(Find("/Script/CoreUObject.Class"));
        const auto bits = pool.indirect_bits ? pool.indirect_bits : subsystem + l.PoolOffset + offsetof(ClassSet, bits);
        std::vector<uintptr_t> classes;
        uint32_t allocated{};
        for (int32_t i = 0; i < pool.count; ++i) {
            if (i % 32 == 0 && !Read(bits + sizeof(uint32_t) * (i / 32), allocated)) return false;
            if (!(allocated & (uint32_t{1} << (i % 32)))) continue;
            uintptr_t cls{};
            if (!Read(pool.data + uint64_t(l.PoolElementStride) * i, cls) || !IsA(cls, class_type)) return false;
            const auto name = Name(cls + l.ObjectName);
            if (std::any_of(tags.begin(), tags.end(), [&](const auto& tag) { return MatchesVehicle(name, tag); })) classes.push_back(cls);
        }
        // The native routine removes only these class keys, drains their pending-destroy
        // entries, updates pool counters, and calls UWorld::DestroyActor for their instances.
        // Snapshot the keys first because each call mutates the pool's sparse map.
        for (const auto cls : classes) {
            const ClassElement element{cls};
            ClassSet selection{};
            selection.data = reinterpret_cast<uintptr_t>(&element);
            if (!ReleasePoolCall(release_pooled, subsystem, selection)) return false;
        }
        return true;
    }
    #endif

};
} // namespace mod_manager
