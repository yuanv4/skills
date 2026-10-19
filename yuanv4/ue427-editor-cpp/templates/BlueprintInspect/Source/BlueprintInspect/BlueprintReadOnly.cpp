#include "BlueprintReadOnly.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Widget.h"
#include "Components/PanelWidget.h"
#include "EdGraph/EdGraph.h"
#include "EdGraph/EdGraphPin.h"
#include "EdGraphSchema_K2.h"
#include "Engine/Blueprint.h"
#include "HAL/FileManager.h"
#include "Json.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "String/LexFromString.h"
#if PLATFORM_WINDOWS
#include "Windows/WindowsHWrapper.h"
#endif
#include "UObject/Package.h"
#include "UObject/UnrealType.h"
#include "WidgetBlueprint.h"

namespace
{
using FItems = TArray<TSharedPtr<FJsonValue>>;
using FObject = TSharedRef<FJsonObject>;
FString Path(const UObject* Object) { return Object ? Object->GetPathName() : FString(); }
void Add(FItems& Items, FObject Object) { Items.Add(MakeShared<FJsonValueObject>(Object)); }
void Text(FItems& Items, const FString& Value) { Items.Add(MakeShared<FJsonValueString>(Value)); }

FObject PinType(const FEdGraphPinType& Type)
{
    FObject J = MakeShared<FJsonObject>();
    J->SetStringField(TEXT("category"), Type.PinCategory.ToString());
    J->SetStringField(TEXT("subcategory"), Type.PinSubCategory.ToString());
    J->SetStringField(TEXT("subcategory_object"), Path(Type.PinSubCategoryObject.Get()));
    FObject Member = MakeShared<FJsonObject>();
    Member->SetStringField(TEXT("parent"), Path(Type.PinSubCategoryMemberReference.MemberParent));
    Member->SetStringField(TEXT("name"), Type.PinSubCategoryMemberReference.MemberName.ToString());
    Member->SetStringField(TEXT("guid"), Type.PinSubCategoryMemberReference.MemberGuid.ToString());
    J->SetObjectField(TEXT("subcategory_member_reference"), Member);
    const TCHAR* Container = TEXT("unknown");
    switch (Type.ContainerType)
    {
        case EPinContainerType::None: Container = TEXT("none"); break;
        case EPinContainerType::Array: Container = TEXT("array"); break;
        case EPinContainerType::Set: Container = TEXT("set"); break;
        case EPinContainerType::Map: Container = TEXT("map"); break;
    }
    J->SetStringField(TEXT("container"), Container);
    J->SetNumberField(TEXT("container_value"), static_cast<int32>(Type.ContainerType));
    J->SetBoolField(TEXT("is_reference"), Type.bIsReference);
    J->SetBoolField(TEXT("is_const"), Type.bIsConst);
    J->SetBoolField(TEXT("is_weak_pointer"), Type.bIsWeakPointer);
    J->SetBoolField(TEXT("is_uobject_wrapper"), Type.bIsUObjectWrapper);
    FObject Terminal = MakeShared<FJsonObject>();
    Terminal->SetStringField(TEXT("category"), Type.PinValueType.TerminalCategory.ToString());
    Terminal->SetStringField(TEXT("subcategory"), Type.PinValueType.TerminalSubCategory.ToString());
    Terminal->SetStringField(TEXT("subcategory_object"), Path(Type.PinValueType.TerminalSubCategoryObject.Get()));
    Terminal->SetBoolField(TEXT("is_const"), Type.PinValueType.bTerminalIsConst);
    Terminal->SetBoolField(TEXT("is_weak_pointer"), Type.PinValueType.bTerminalIsWeakPointer);
    Terminal->SetBoolField(TEXT("is_uobject_wrapper"), Type.PinValueType.bTerminalIsUObjectWrapper);
    J->SetObjectField(TEXT("map_value_terminal"), Terminal);
    return J;
}

// Path + array slot disambiguates even missing/duplicate serialized GUIDs. IDs are report-local.
FString PinKey(const UEdGraphPin* Pin)
{
    return Pin ? Path(Pin->GetOwningNode()) + TEXT("/pin[") +
        FString::FromInt(Pin->GetOwningNode()->Pins.Find(const_cast<UEdGraphPin*>(Pin))) + TEXT("]") : FString();
}
FObject Endpoint(const UEdGraphPin* Pin, bool Included)
{
    FObject J = MakeShared<FJsonObject>();
    J->SetStringField(TEXT("id"), PinKey(Pin));
    J->SetStringField(TEXT("graph"), Path(Pin->GetOwningNode()->GetGraph()));
    J->SetStringField(TEXT("node"), Path(Pin->GetOwningNode()));
    J->SetNumberField(TEXT("pin_index"), Pin->GetOwningNode()->Pins.Find(const_cast<UEdGraphPin*>(Pin)));
    J->SetStringField(TEXT("name"), Pin->PinName.ToString());
    J->SetStringField(TEXT("pin_id"), Pin->PinId.ToString());
    J->SetBoolField(TEXT("details_in_selected_graphs"), Included);
    return J;
}

bool Signatures(UClass* Class, FObject J, FString& Error)
{
    J->SetStringField(TEXT("class"), Path(Class));
    J->SetBoolField(TEXT("available"), Class != nullptr);
    J->SetStringField(TEXT("scope"), TEXT("functions declared on this class only; inherited functions excluded; includes compiler-generated functions"));
    FItems Functions;
    int32 ParameterCount = 0;
    if (Class) for (TFieldIterator<UFunction> It(Class, EFieldIteratorFlags::ExcludeSuper); It; ++It)
    {
        if (Functions.Num() >= 512) { Error = TEXT("Function limit 512 exceeded"); return false; }
        UFunction* Function = *It;
        FObject F = MakeShared<FJsonObject>();
        F->SetStringField(TEXT("name"), Function->GetName());
        F->SetStringField(TEXT("path"), Path(Function));
        F->SetStringField(TEXT("flags_hex"), FString::Printf(TEXT("%08x"), static_cast<uint32>(Function->FunctionFlags)));
        F->SetBoolField(TEXT("is_event"), Function->HasAnyFunctionFlags(FUNC_Event));
        FItems Parameters;
        for (TFieldIterator<FProperty> Prop(Function, EFieldIteratorFlags::ExcludeSuper); Prop; ++Prop)
        {
            if (!Prop->HasAnyPropertyFlags(CPF_Parm)) continue;
            if (++ParameterCount > 4096) { Error = TEXT("Parameter limit 4096 exceeded"); return false; }
            FObject P = MakeShared<FJsonObject>();
            P->SetStringField(TEXT("name"), Prop->GetName());
            P->SetStringField(TEXT("cpp_type"), Prop->GetCPPType());
            P->SetStringField(TEXT("property_class"), Prop->GetClass()->GetName());
            P->SetStringField(TEXT("flags_hex"), FString::Printf(TEXT("%016llx"), static_cast<uint64>(Prop->GetPropertyFlags())));
            P->SetNumberField(TEXT("array_dim"), Prop->ArrayDim);
            P->SetBoolField(TEXT("is_return"), Prop->HasAnyPropertyFlags(CPF_ReturnParm));
            P->SetBoolField(TEXT("is_out"), Prop->HasAnyPropertyFlags(CPF_OutParm));
            FEdGraphPinType Type;
            const bool Converted = GetDefault<UEdGraphSchema_K2>()->ConvertPropertyToPinType(*Prop, Type);
            P->SetBoolField(TEXT("pin_type_supported"), Converted);
            if (Converted) P->SetObjectField(TEXT("pin_type"), PinType(Type));
            Add(Parameters, P);
        }
        F->SetArrayField(TEXT("parameters"), Parameters);
        Add(Functions, F);
    }
    J->SetArrayField(TEXT("functions"), Functions);
    return true;
}

bool Inspect(UBlueprint* BP, const FString& Selector, bool Summary, int32 MaxNodes, int32 MaxPins,
             FObject Report, FString& Error)
{
    Report->SetStringField(TEXT("asset"), Path(BP));
    Report->SetStringField(TEXT("asset_class"), Path(BP->GetClass()));
    Report->SetNumberField(TEXT("blueprint_type"), BP->BlueprintType);
    Report->SetStringField(TEXT("parent_class"), Path(BP->ParentClass));
    Report->SetNumberField(TEXT("blueprint_status"), BP->Status);
    FItems Interfaces;
    for (const FBPInterfaceDescription& Interface : BP->ImplementedInterfaces) Text(Interfaces, Path(Interface.Interface.Get()));
    Report->SetArrayField(TEXT("declared_interfaces"), Interfaces);
    FItems InheritedInterfaces;
    int32 Ancestors = 0;
    for (UClass* Class = BP->ParentClass; Class; Class = Class->GetSuperClass())
    {
        if (++Ancestors > 128 || InheritedInterfaces.Num() + Class->Interfaces.Num() > 512)
        { Error = TEXT("Ancestor/interface limit exceeded"); return false; }
        for (const FImplementedInterface& Interface : Class->Interfaces) Text(InheritedInterfaces, Path(Interface.Class));
    }
    Report->SetArrayField(TEXT("ancestor_interfaces_may_repeat"), InheritedInterfaces);
    if (BP->NewVariables.Num() > 512 || BP->ImplementedInterfaces.Num() > 512)
    { Error = TEXT("Variable/interface limit 512 exceeded"); return false; }
    FItems Variables;
    for (const FBPVariableDescription& Variable : BP->NewVariables)
    {
        FObject V = MakeShared<FJsonObject>();
        V->SetStringField(TEXT("name"), Variable.VarName.ToString());
        V->SetStringField(TEXT("guid"), Variable.VarGuid.ToString());
        V->SetObjectField(TEXT("pin_type"), PinType(Variable.VarType));
        V->SetStringField(TEXT("property_flags_hex"), FString::Printf(TEXT("%016llx"), Variable.PropertyFlags));
        V->SetStringField(TEXT("default_value"), Variable.DefaultValue);
        Add(Variables, V);
    }
    Report->SetArrayField(TEXT("declared_variables"), Variables);
    FObject Generated = MakeShared<FJsonObject>(), Skeleton = MakeShared<FJsonObject>();
    if (!Signatures(BP->GeneratedClass, Generated, Error) || !Signatures(BP->SkeletonGeneratedClass, Skeleton, Error)) return false;
    Report->SetObjectField(TEXT("generated_signatures"), Generated);
    Report->SetObjectField(TEXT("skeleton_signatures"), Skeleton);

    TArray<UEdGraph*> Graphs;
    BP->GetAllGraphs(Graphs);
    TSet<UEdGraph*> UniqueGraphs;
    TSet<UEdGraphPin*> AllPins, SelectedPins;
    int32 NodeCount = 0, PinCount = 0, LinkCount = 0;
    bool Found = Selector.IsEmpty();
    // Preflight the asset-local catalog even in summary/selected mode. Fail instead of truncating.
    for (UEdGraph* Graph : Graphs)
    {
        if (!Graph || UniqueGraphs.Contains(Graph)) continue;
        UniqueGraphs.Add(Graph);
        if (UniqueGraphs.Num() > 128) { Error = TEXT("Graph limit 128 exceeded"); return false; }
        const bool Selected = Selector.IsEmpty() || Path(Graph) == Selector;
        Found |= Selected;
        NodeCount += Graph->Nodes.Num();
        if (NodeCount > MaxNodes) { Error = TEXT("MaxNodes exceeded; no graph details emitted"); return false; }
        for (UEdGraphNode* Node : Graph->Nodes)
        {
            if (!Node) { Error = TEXT("Null node in graph"); return false; }
            PinCount += Node->Pins.Num();
            if (PinCount > MaxPins) { Error = TEXT("MaxPins exceeded; no graph details emitted"); return false; }
            for (UEdGraphPin* Pin : Node->Pins)
            {
                if (!Pin || Pin->GetOwningNodeUnchecked() != Node || AllPins.Contains(Pin))
                { Error = TEXT("Null/duplicate/unowned pin; cannot assign unambiguous IDs"); return false; }
                AllPins.Add(Pin);
                if (Selected && !Summary) SelectedPins.Add(Pin);
                LinkCount += Pin->LinkedTo.Num();
                if (LinkCount > 20000) { Error = TEXT("Link limit 20000 exceeded"); return false; }
            }
        }
    }
    if (!Found) { Error = TEXT("Graph selector must equal an exact graph object path from summary"); return false; }
    FItems GraphItems, Endpoints;
    TSet<UEdGraphPin*> ReferencedPins = SelectedPins;
    UniqueGraphs.Empty();
    for (UEdGraph* Graph : Graphs)
    {
        if (!Graph || UniqueGraphs.Contains(Graph)) continue;
        UniqueGraphs.Add(Graph);
        if (!Selector.IsEmpty() && Path(Graph) != Selector) continue;
        FObject G = MakeShared<FJsonObject>();
        G->SetStringField(TEXT("path"), Path(Graph));
        G->SetStringField(TEXT("name"), Graph->GetName());
        G->SetStringField(TEXT("guid"), Graph->GraphGuid.ToString());
        G->SetStringField(TEXT("schema"), Path(Graph->GetSchema()));
        G->SetNumberField(TEXT("node_count"), Graph->Nodes.Num());
        FItems Nodes;
        if (!Summary) for (UEdGraphNode* Node : Graph->Nodes)
        {
            FObject N = MakeShared<FJsonObject>();
            N->SetStringField(TEXT("path"), Path(Node));
            N->SetStringField(TEXT("name"), Node->GetName());
            N->SetStringField(TEXT("class"), Path(Node->GetClass()));
            N->SetStringField(TEXT("guid"), Node->NodeGuid.ToString());
            FItems Pins;
            for (UEdGraphPin* Pin : Node->Pins)
            {
                FObject P = Endpoint(Pin, true);
                P->SetStringField(TEXT("direction"), Pin->Direction == EGPD_Output ? TEXT("output") : Pin->Direction == EGPD_Input ? TEXT("input") : TEXT("unknown"));
                P->SetObjectField(TEXT("type"), PinType(Pin->PinType));
                P->SetStringField(TEXT("default_value"), Pin->DefaultValue);
                P->SetStringField(TEXT("autogenerated_default_value"), Pin->AutogeneratedDefaultValue);
                P->SetStringField(TEXT("default_object"), Path(Pin->DefaultObject));
                P->SetStringField(TEXT("default_text_display"), Pin->DefaultTextValue.ToString());
                P->SetStringField(TEXT("persistent_guid"), Pin->PersistentGuid.ToString());
                FItems Links;
                for (UEdGraphPin* Linked : Pin->LinkedTo)
                {
                    if (!Linked || !AllPins.Contains(Linked) || !Linked->LinkedTo.Contains(Pin))
                    { Error = TEXT("Unresolved/nonreciprocal link outside asset-local graph catalog"); return false; }
                    Text(Links, PinKey(Linked));
                    ReferencedPins.Add(Linked);
                }
                P->SetArrayField(TEXT("linked_to"), Links);
                Add(Pins, P);
            }
            N->SetArrayField(TEXT("pins"), Pins);
            Add(Nodes, N);
        }
        G->SetArrayField(TEXT("nodes"), Nodes);
        Add(GraphItems, G);
    }
    // Catalog entries resolve every emitted LinkedTo, including a target outside a selected graph.
    for (UEdGraphPin* Pin : ReferencedPins) Add(Endpoints, Endpoint(Pin, SelectedPins.Contains(Pin)));
    Report->SetArrayField(TEXT("graphs"), GraphItems);
    Report->SetArrayField(TEXT("pin_endpoints"), Endpoints);
    Report->SetNumberField(TEXT("asset_graph_count"), UniqueGraphs.Num());
    Report->SetNumberField(TEXT("asset_node_count"), NodeCount);
    Report->SetNumberField(TEXT("asset_pin_count"), PinCount);
    Report->SetNumberField(TEXT("asset_directed_link_count"), LinkCount);
    Report->SetBoolField(TEXT("graph_details_complete_for_asset"), !Summary && Selector.IsEmpty());

    FObject UMG = MakeShared<FJsonObject>();
    UWidgetBlueprint* WidgetBP = Cast<UWidgetBlueprint>(BP);
    UMG->SetBoolField(TEXT("applicable"), WidgetBP != nullptr);
    UMG->SetStringField(TEXT("scope"), TEXT("asset-local WidgetTree hierarchy; no foreign UserWidget trees, slots, bindings, properties or animations"));
    FItems Widgets;
    if (WidgetBP && WidgetBP->WidgetTree)
    {
        TArray<UWidget*> LocalWidgets;
        WidgetBP->WidgetTree->GetAllWidgets(LocalWidgets);
        if (LocalWidgets.Num() > 2000) { Error = TEXT("Widget limit 2000 exceeded"); return false; }
        UMG->SetStringField(TEXT("root"), Path(WidgetBP->WidgetTree->RootWidget));
        for (UWidget* Widget : LocalWidgets)
        {
            FObject W = MakeShared<FJsonObject>();
            W->SetStringField(TEXT("path"), Path(Widget));
            W->SetStringField(TEXT("name"), Widget->GetName());
            W->SetStringField(TEXT("class"), Path(Widget->GetClass()));
            W->SetStringField(TEXT("panel_parent"), Path(Widget->GetParent()));
            Add(Widgets, W);
        }
    }
    UMG->SetArrayField(TEXT("widgets"), Widgets);
    Report->SetObjectField(TEXT("umg"), UMG);
    Report->SetBoolField(TEXT("package_dirty_after_load"), BP->GetOutermost()->IsDirty());
    return true;
}

int32 CountOption(const FString& Params, const TCHAR* Option)
{
    const TCHAR* Cursor = *Params;
    FString Token;
    int32 Count = 0;
    while (FParse::Token(Cursor, Token, false)) if (Token.StartsWith(Option, ESearchCase::IgnoreCase)) ++Count;
    return Count;
}
}

UBlueprintReadOnlyCommandlet::UBlueprintReadOnlyCommandlet()
{
    IsClient = false; IsServer = false; IsEditor = true; LogToConsole = true;
}

int32 UBlueprintReadOnlyCommandlet::Main(const FString& Params)
{
    FString Asset, Output, Selector;
    FParse::Value(*Params, TEXT("Asset="), Asset);
    FParse::Value(*Params, TEXT("Output="), Output);
    FParse::Value(*Params, TEXT("Graph="), Selector);
    const bool Summary = FParse::Param(*Params, TEXT("Summary"));
    FString ReportDir = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("BlueprintInspectReports"));
    FPaths::NormalizeDirectoryName(ReportDir);
    FString FullOutput = Output;
    FPaths::NormalizeFilename(FullOutput);
    const bool Collapsed = FPaths::CollapseRelativeDirectories(FullOutput);
    const FString Base = FPaths::GetBaseFilename(FullOutput);
    bool SafeBase = Base.Len() > 0 && Base.Len() <= 96;
    for (TCHAR C : Base)
        SafeBase &= (C >= TCHAR('a') && C <= TCHAR('z')) || (C >= TCHAR('A') && C <= TCHAR('Z')) ||
                    (C >= TCHAR('0') && C <= TCHAR('9')) || C == TCHAR('_') || C == TCHAR('-');
    const FString Upper = Base.ToUpper();
    SafeBase &= Upper != TEXT("CON") && Upper != TEXT("PRN") && Upper != TEXT("AUX") && Upper != TEXT("NUL");
    if (Upper.Len() == 4 && (Upper.StartsWith(TEXT("COM")) || Upper.StartsWith(TEXT("LPT"))) &&
        Upper[3] >= TCHAR('1') && Upper[3] <= TCHAR('9')) SafeBase = false;
    // Fixed writable report directory, safe ASCII basename, no UNC/device paths or alternate streams.
    if (CountOption(Params, TEXT("-Output=")) != 1 || Output.Len() < 4 || Output[1] != TCHAR(':') ||
        !FChar::IsAlpha(Output[0]) || (Output[2] != TCHAR('/') && Output[2] != TCHAR('\\')) ||
        FPaths::IsRelative(Output) || Output.Mid(2).Contains(TEXT(":")) || !Collapsed ||
        !FPaths::GetPath(FullOutput).Equals(ReportDir, ESearchCase::IgnoreCase) ||
        !SafeBase || FPaths::GetExtension(FullOutput) != TEXT("json") ||
        IFileManager::Get().FileExists(*FullOutput) || IFileManager::Get().DirectoryExists(*FullOutput))
    {
        UE_LOG(LogTemp, Error, TEXT("Output must be ONE NEW absolute drive path ending .json directly in <project>/Saved/BlueprintInspectReports"));
        return 2; // Cannot safely write an error report to an invalid/existing destination.
    }
    FObject Report = MakeShared<FJsonObject>();
    Report->SetStringField(TEXT("schema"), TEXT("ue427-blueprint-readonly-v1"));
    Report->SetStringField(TEXT("requested_asset"), Asset);
    Report->SetBoolField(TEXT("summary"), Summary);
    Report->SetStringField(TEXT("graph_selector"), Selector);
    Report->SetStringField(TEXT("scope"), TEXT("one saved Blueprint loaded from disk; asset-local GetAllGraphs, NewVariables, declared interfaces; generated and skeleton declared signatures separate; inherited variables/graphs/functions excluded"));
    Report->SetStringField(TEXT("read_effects"), TEXT("no explicit asset compilation, modification or save; LOAD_DisableCompileOnLoad is not recursive: dependencies may compile on load; UE PostLoad/fixups, logs, caches and Saved files can change memory/disk outside target asset bytes"));
    FItems Unsupported;
    for (const TCHAR* Item : { TEXT("N2C/full Blueprint semantics, runtime/PIE/visual/cook"),
        TEXT("node-specific properties, macro expansion, bytecode, CDO/component/default-object values"),
        TEXT("private deprecated bIsArray_DEPRECATED; active ContainerType emitted instead"),
        TEXT("split-pin parent/subpin/pass-through relationships and pin UI flags"),
        TEXT("FText identity/localization metadata; only display text emitted"),
        TEXT("UMG slots, bindings, animations, foreign UserWidget/inherited trees and named-slot attachment edges") }) Text(Unsupported, Item);
    Report->SetArrayField(TEXT("unsupported"), Unsupported);
    Report->SetArrayField(TEXT("modified"), FItems());
    Report->SetArrayField(TEXT("saved"), FItems());
    Report->SetBoolField(TEXT("complete_blueprint_semantics"), false);
    FString Error;
    int32 MaxNodes = 2000, MaxPins = 10000;
    FString Limit;
    if (FParse::Value(*Params, TEXT("MaxNodes="), Limit) && (!LexTryParseString(MaxNodes, *Limit) || MaxNodes < 1 || MaxNodes > 2000))
        Error = TEXT("MaxNodes must be an integer in 1..2000");
    if (FParse::Value(*Params, TEXT("MaxPins="), Limit) && (!LexTryParseString(MaxPins, *Limit) || MaxPins < 1 || MaxPins > 10000))
        Error = TEXT("MaxPins must be an integer in 1..10000");
    Report->SetNumberField(TEXT("max_nodes"), MaxNodes);
    Report->SetNumberField(TEXT("max_pins"), MaxPins);
    Report->SetStringField(TEXT("fixed_limits"), TEXT("128 graphs; 512 variables/interfaces; 128 ancestors; 512 functions and 4096 parameters per class; 20000 directed links; 2000 widgets; 16 MiB UTF-8 report; bounds fail, never truncate"));
    if (Summary && !Selector.IsEmpty()) Error = TEXT("Summary and Graph are mutually exclusive");
    if (CountOption(Params, TEXT("-Asset=")) != 1 || Asset.Contains(TEXT(":")) ||
        !FPackageName::IsValidObjectPath(Asset) || FPackageName::ObjectPathToObjectName(Asset).Contains(TEXT(".")))
        Error = TEXT("Asset must be ONE explicit top-level saved object path /Mount/Package.Asset (no class/export-text/subobject paths)");
    FString PackageFile;
    if (Error.IsEmpty() && !FPackageName::DoesPackageExist(FPackageName::ObjectPathToPackageName(Asset), nullptr, &PackageFile))
        Error = TEXT("Asset package does not exist on disk");
    if (Error.IsEmpty())
    {
        Report->SetStringField(TEXT("package_file"), FPaths::ConvertRelativePathToFull(PackageFile));
        UObject* Object = StaticLoadObject(UObject::StaticClass(), nullptr, *Asset, nullptr, LOAD_NoRedirects | LOAD_DisableCompileOnLoad);
        UBlueprint* BP = Cast<UBlueprint>(Object);
        if (!BP) Error = TEXT("Object missing or not a UBlueprint; redirects are not followed");
        else if (Path(BP) != Asset) Error = TEXT("Loaded identity differs from requested object path");
        else Inspect(BP, Selector, Summary, MaxNodes, MaxPins, Report, Error);
    }
    FItems Errors;
    if (!Error.IsEmpty()) { Text(Errors, Error); UE_LOG(LogTemp, Error, TEXT("%s"), *Error); }
    Report->SetArrayField(TEXT("errors"), Errors);
    Report->SetStringField(TEXT("status"), Error.IsEmpty() ? TEXT("ok") : TEXT("error"));
    Report->SetBoolField(TEXT("requested_scope_complete"), Error.IsEmpty());
    FString Json;
    if (!FJsonSerializer::Serialize(Report, TJsonWriterFactory<>::Create(&Json))) return 3;
    FTCHARToUTF8 Bytes(*Json);
    if (Bytes.Length() > 16 * 1024 * 1024) { UE_LOG(LogTemp, Error, TEXT("Report exceeds 16 MiB; no report written")); return 3; }
    IFileManager::Get().MakeDirectory(*ReportDir, true);
    // UE4.27 FILEWRITE_NoReplaceExisting checks existence before OpenWrite(CREATE_ALWAYS).
    // Windows CREATE_NEW also refuses a destination created between validation and this open.
#if PLATFORM_WINDOWS
    FString NativeOutput = FullOutput;
    FPaths::MakePlatformFilename(NativeOutput);
    HANDLE Handle = ::CreateFileW(*NativeOutput, GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (Handle == INVALID_HANDLE_VALUE)
    {
        const DWORD Code = ::GetLastError();
        UE_LOG(LogTemp, Error, TEXT("Cannot create NEW report; Windows error %lu"), Code);
        return Code == ERROR_FILE_EXISTS || Code == ERROR_ALREADY_EXISTS ? 2 : 3;
    }
    DWORD BytesWritten = 0;
    const bool Written = ::WriteFile(Handle, Bytes.Get(), static_cast<DWORD>(Bytes.Length()), &BytesWritten, nullptr) &&
        BytesWritten == static_cast<DWORD>(Bytes.Length());
    const bool Closed = ::CloseHandle(Handle) != 0;
    if (!Written || !Closed) { UE_LOG(LogTemp, Error, TEXT("Report write/close failed; partial new report may remain")); return 3; }
#else
    UE_LOG(LogTemp, Error, TEXT("This report writer requires Windows")); return 3;
#endif
    UE_LOG(LogTemp, Display, TEXT("BlueprintReadOnly report %s; status=%s"), *FullOutput, Error.IsEmpty() ? TEXT("ok") : TEXT("error"));
    return Error.IsEmpty() ? 0 : 1;
}
