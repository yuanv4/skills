#include "Commandlets/N2CBlueprintCommandlet.h"

#include "AssetRegistry/AssetRegistryModule.h"
#include "AssetRegistry/IAssetRegistry.h"
#include "BaseWidgetBlueprint.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Widget.h"
#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"
#include "EdGraph/EdGraph.h"
#include "EdGraph/EdGraphNode.h"
#include "EdGraph/EdGraphPin.h"
#include "EdGraphNode_Comment.h"
#include "Engine/Blueprint.h"
#include "Engine/BlueprintGeneratedClass.h"
#include "Engine/MemberReference.h"
#include "Engine/SCS_Node.h"
#include "Engine/SimpleConstructionScript.h"
#include "Engine/UserDefinedEnum.h"
#include "Engine/UserDefinedStruct.h"
#include "HAL/FileManager.h"
#include "K2Node_CallFunction.h"
#include "K2Node_Event.h"
#include "K2Node_FunctionEntry.h"
#include "K2Node_FunctionResult.h"
#include "K2Node_IfThenElse.h"
#include "K2Node_Knot.h"
#include "K2Node_ExecutionSequence.h"
#include "K2Node_Variable.h"
#include "K2Node_VariableGet.h"
#include "K2Node_VariableSet.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Modules/ModuleManager.h"
#include "Policies/CondensedJsonPrintPolicy.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"
#include "UObject/UnrealType.h"
#include "UObject/EnumProperty.h"
#include "WidgetBlueprint.h"
#include "Animation/WidgetAnimation.h"

namespace
{
constexpr int32 SchemaVersion = 1;

using FJsonObjectPtr = TSharedPtr<FJsonObject>;
using FJsonValuePtr = TSharedPtr<FJsonValue>;

FString ObjectPath(const UObject* Object)
{
    return Object ? Object->GetPathName() : FString();
}

FString GuidString(const FGuid& Guid)
{
    return Guid.IsValid() ? Guid.ToString(EGuidFormats::DigitsWithHyphens) : FString();
}

TArray<FJsonValuePtr> ObjectArray(const TArray<FJsonObjectPtr>& Objects)
{
    TArray<FJsonValuePtr> Values;
    Values.Reserve(Objects.Num());
    for (const FJsonObjectPtr& Object : Objects)
    {
        Values.Add(MakeShared<FJsonValueObject>(Object));
    }
    return Values;
}

TArray<FJsonValuePtr> StringArray(const TArray<FString>& Strings)
{
    TArray<FJsonValuePtr> Values;
    Values.Reserve(Strings.Num());
    for (const FString& String : Strings)
    {
        Values.Add(MakeShared<FJsonValueString>(String));
    }
    return Values;
}

FString ContainerName(const FEdGraphPinType& Type)
{
    if (Type.IsArray()) return TEXT("Array");
    if (Type.IsSet()) return TEXT("Set");
    if (Type.IsMap()) return TEXT("Map");
    return TEXT("None");
}

FJsonObjectPtr TerminalTypeJson(const FEdGraphTerminalType& Type)
{
    FJsonObjectPtr Json = MakeShared<FJsonObject>();
    Json->SetStringField(TEXT("category"), Type.TerminalCategory.ToString());
    Json->SetStringField(TEXT("subcategory"), Type.TerminalSubCategory.ToString());
    Json->SetStringField(TEXT("type_path"), ObjectPath(Type.TerminalSubCategoryObject.Get()));
    Json->SetBoolField(TEXT("const"), Type.bTerminalIsConst);
    Json->SetBoolField(TEXT("weak"), Type.bTerminalIsWeakPointer);
    return Json;
}

FJsonObjectPtr PinTypeJson(const FEdGraphPinType& Type)
{
    FJsonObjectPtr Json = MakeShared<FJsonObject>();
    Json->SetStringField(TEXT("category"), Type.PinCategory.ToString());
    Json->SetStringField(TEXT("subcategory"), Type.PinSubCategory.ToString());
    Json->SetStringField(TEXT("type_path"), ObjectPath(Type.PinSubCategoryObject.Get()));
    Json->SetStringField(TEXT("container"), ContainerName(Type));
    Json->SetBoolField(TEXT("reference"), Type.bIsReference);
    Json->SetBoolField(TEXT("const"), Type.bIsConst);
    Json->SetBoolField(TEXT("weak"), Type.bIsWeakPointer);
    if (Type.IsMap())
    {
        Json->SetObjectField(TEXT("value_type"), TerminalTypeJson(Type.PinValueType));
    }
    return Json;
}

FJsonObjectPtr PropertyTypeJson(const FProperty* Property)
{
    FJsonObjectPtr Json = MakeShared<FJsonObject>();
    Json->SetStringField(TEXT("category"), Property ? Property->GetClass()->GetName() : FString());
    Json->SetStringField(TEXT("cpp_type"), Property ? Property->GetCPPType() : FString());
    if (!Property)
    {
        return Json;
    }

    if (const FArrayProperty* Array = CastField<FArrayProperty>(Property))
    {
        Json->SetObjectField(TEXT("element"), PropertyTypeJson(Array->Inner));
    }
    else if (const FSetProperty* Set = CastField<FSetProperty>(Property))
    {
        Json->SetObjectField(TEXT("element"), PropertyTypeJson(Set->ElementProp));
    }
    else if (const FMapProperty* Map = CastField<FMapProperty>(Property))
    {
        Json->SetObjectField(TEXT("key"), PropertyTypeJson(Map->KeyProp));
        Json->SetObjectField(TEXT("value"), PropertyTypeJson(Map->ValueProp));
    }
    else if (const FStructProperty* Struct = CastField<FStructProperty>(Property))
    {
        Json->SetStringField(TEXT("struct_path"), ObjectPath(Struct->Struct));
    }
    else if (const FEnumProperty* Enum = CastField<FEnumProperty>(Property))
    {
        Json->SetStringField(TEXT("enum_path"), ObjectPath(Enum->GetEnum()));
        Json->SetObjectField(TEXT("underlying"), PropertyTypeJson(Enum->GetUnderlyingProperty()));
    }
    else if (const FByteProperty* Byte = CastField<FByteProperty>(Property))
    {
        Json->SetStringField(TEXT("enum_path"), ObjectPath(Byte->Enum));
    }
    else if (const FClassProperty* Class = CastField<FClassProperty>(Property))
    {
        Json->SetStringField(TEXT("property_class_path"), ObjectPath(Class->PropertyClass));
        Json->SetStringField(TEXT("meta_class_path"), ObjectPath(Class->MetaClass));
    }
    else if (const FSoftClassProperty* SoftClass = CastField<FSoftClassProperty>(Property))
    {
        Json->SetStringField(TEXT("property_class_path"), ObjectPath(SoftClass->PropertyClass));
        Json->SetStringField(TEXT("meta_class_path"), ObjectPath(SoftClass->MetaClass));
    }
    else if (const FObjectPropertyBase* Object = CastField<FObjectPropertyBase>(Property))
    {
        Json->SetStringField(TEXT("property_class_path"), ObjectPath(Object->PropertyClass));
    }
    else if (const FInterfaceProperty* Interface = CastField<FInterfaceProperty>(Property))
    {
        Json->SetStringField(TEXT("interface_path"), ObjectPath(Interface->InterfaceClass));
    }
    else if (const FDelegateProperty* Delegate = CastField<FDelegateProperty>(Property))
    {
        Json->SetStringField(TEXT("signature_path"), ObjectPath(Delegate->SignatureFunction));
    }
    else if (const FMulticastDelegateProperty* MulticastDelegate = CastField<FMulticastDelegateProperty>(Property))
    {
        Json->SetStringField(TEXT("signature_path"), ObjectPath(MulticastDelegate->SignatureFunction));
    }
    return Json;
}

FJsonObjectPtr MemberReferenceJson(const FMemberReference& Reference)
{
    FJsonObjectPtr Json = MakeShared<FJsonObject>();
    Json->SetStringField(TEXT("name"), Reference.GetMemberName().ToString());
    Json->SetStringField(TEXT("parent_class_path"), ObjectPath(Reference.GetMemberParentClass()));
    Json->SetBoolField(TEXT("self"), Reference.IsSelfContext());
    Json->SetBoolField(TEXT("local"), Reference.IsLocalScope());
    Json->SetStringField(TEXT("scope"), Reference.GetMemberScopeName());
    return Json;
}

FJsonObjectPtr VariableJson(const FBPVariableDescription& Variable, const UBlueprint* Blueprint)
{
    FJsonObjectPtr Json = MakeShared<FJsonObject>();
    Json->SetStringField(TEXT("name"), Variable.VarName.ToString());
    Json->SetStringField(TEXT("id"), GuidString(Variable.VarGuid));
    Json->SetObjectField(TEXT("type"), PinTypeJson(Variable.VarType));
    Json->SetStringField(TEXT("friendly_name"), Variable.FriendlyName);
    Json->SetStringField(TEXT("category"), Variable.Category.ToString());
    Json->SetStringField(TEXT("property_flags"), FString::Printf(TEXT("%llu"), Variable.PropertyFlags));
    Json->SetStringField(TEXT("rep_notify"), Variable.RepNotifyFunc.ToString());
    Json->SetNumberField(TEXT("replication_condition"), static_cast<int32>(Variable.ReplicationCondition.GetValue()));

    FString DefaultValue = Variable.DefaultValue;
    if (Blueprint && Blueprint->GeneratedClass)
    {
        if (const FProperty* Property = FindFProperty<FProperty>(Blueprint->GeneratedClass, Variable.VarName))
        {
            UObject* CDO = Blueprint->GeneratedClass->GetDefaultObject(false);
            if (CDO)
            {
                FString Exported;
                Property->ExportText_InContainer(0, Exported, CDO, CDO, CDO, PPF_None);
                DefaultValue = MoveTemp(Exported);
            }
        }
    }
    Json->SetStringField(TEXT("default_value"), DefaultValue);
    return Json;
}

FString NodeKind(const UEdGraphNode* Node)
{
    if (Node->IsA<UK2Node_VariableGet>()) return TEXT("VariableGet");
    if (Node->IsA<UK2Node_VariableSet>()) return TEXT("VariableSet");
    if (Node->IsA<UK2Node_CallFunction>()) return TEXT("CallFunction");
    if (Node->IsA<UK2Node_Event>()) return TEXT("Event");
    if (Node->IsA<UK2Node_IfThenElse>()) return TEXT("Branch");
    if (Node->IsA<UK2Node_ExecutionSequence>()) return TEXT("Sequence");
    if (Node->IsA<UK2Node_FunctionEntry>()) return TEXT("FunctionEntry");
    if (Node->IsA<UK2Node_FunctionResult>()) return TEXT("FunctionResult");
    if (Node->IsA<UK2Node_Knot>()) return TEXT("Reroute");
    if (Node->IsA<UEdGraphNode_Comment>()) return TEXT("Comment");
    return TEXT("Node");
}

FJsonObjectPtr PinJson(const UEdGraphPin* Pin)
{
    FJsonObjectPtr Json = MakeShared<FJsonObject>();
    Json->SetStringField(TEXT("id"), GuidString(Pin->PinId));
    Json->SetStringField(TEXT("name"), Pin->PinName.ToString());
    Json->SetStringField(TEXT("direction"), Pin->Direction == EGPD_Output ? TEXT("output") : TEXT("input"));
    Json->SetObjectField(TEXT("type"), PinTypeJson(Pin->PinType));
    Json->SetStringField(TEXT("default_value"), Pin->DefaultValue);
    Json->SetStringField(TEXT("default_object_path"), ObjectPath(Pin->DefaultObject));
    Json->SetStringField(TEXT("default_text_value"), Pin->DefaultTextValue.ToString());
    return Json;
}

FJsonObjectPtr NodeJson(const UEdGraphNode* Node)
{
    FJsonObjectPtr Json = MakeShared<FJsonObject>();
    Json->SetStringField(TEXT("id"), GuidString(Node->NodeGuid));
    Json->SetStringField(TEXT("kind"), NodeKind(Node));
    Json->SetStringField(TEXT("node_class_path"), Node->GetClass()->GetPathName());
    Json->SetStringField(TEXT("title"), Node->GetNodeTitle(ENodeTitleType::FullTitle).ToString());
    Json->SetStringField(TEXT("comment"), Node->NodeComment);

    if (const UK2Node_Variable* Variable = Cast<UK2Node_Variable>(Node))
    {
        Json->SetObjectField(TEXT("member"), MemberReferenceJson(Variable->VariableReference));
    }
    else if (const UK2Node_CallFunction* Call = Cast<UK2Node_CallFunction>(Node))
    {
        Json->SetObjectField(TEXT("member"), MemberReferenceJson(Call->FunctionReference));
    }
    else if (const UK2Node_Event* Event = Cast<UK2Node_Event>(Node))
    {
        Json->SetObjectField(TEXT("member"), MemberReferenceJson(Event->EventReference));
    }

    TArray<FJsonObjectPtr> Pins;
    Pins.Reserve(Node->Pins.Num());
    for (const UEdGraphPin* Pin : Node->Pins)
    {
        if (Pin)
        {
            Pins.Add(PinJson(Pin));
        }
    }
    Json->SetArrayField(TEXT("pins"), ObjectArray(Pins));
    return Json;
}

FString GraphKind(const UBlueprint* Blueprint, const UEdGraph* Graph)
{
    if (Blueprint->UbergraphPages.Contains(Graph)) return TEXT("EventGraph");
    if (Blueprint->FunctionGraphs.Contains(Graph)) return TEXT("Function");
    if (Blueprint->MacroGraphs.Contains(Graph)) return TEXT("Macro");
    if (Blueprint->DelegateSignatureGraphs.Contains(Graph)) return TEXT("DelegateSignature");
    return TEXT("Graph");
}

FJsonObjectPtr GraphJson(const UBlueprint* Blueprint, const UEdGraph* Graph)
{
    FJsonObjectPtr Json = MakeShared<FJsonObject>();
    Json->SetStringField(TEXT("name"), Graph->GetName());
    Json->SetStringField(TEXT("kind"), GraphKind(Blueprint, Graph));
    Json->SetStringField(TEXT("path"), Graph->GetPathName());

    TArray<FJsonObjectPtr> LocalVariables;
    for (const UEdGraphNode* Node : Graph->Nodes)
    {
        if (const UK2Node_FunctionEntry* Entry = Cast<UK2Node_FunctionEntry>(Node))
        {
            for (const FBPVariableDescription& Variable : Entry->LocalVariables)
            {
                LocalVariables.Add(VariableJson(Variable, nullptr));
            }
        }
    }
    Json->SetArrayField(TEXT("local_variables"), ObjectArray(LocalVariables));

    TArray<FJsonObjectPtr> Nodes;
    Nodes.Reserve(Graph->Nodes.Num());
    for (const UEdGraphNode* Node : Graph->Nodes)
    {
        if (Node)
        {
            Nodes.Add(NodeJson(Node));
        }
    }
    Json->SetArrayField(TEXT("nodes"), ObjectArray(Nodes));

    TArray<FJsonObjectPtr> Links;
    TSet<FString> SeenLinks;
    for (const UEdGraphNode* Node : Graph->Nodes)
    {
        if (!Node) continue;
        for (const UEdGraphPin* Pin : Node->Pins)
        {
            if (!Pin || Pin->Direction != EGPD_Output) continue;
            for (const UEdGraphPin* LinkedPin : Pin->LinkedTo)
            {
                if (!LinkedPin || LinkedPin->Direction != EGPD_Input || !LinkedPin->GetOwningNode()) continue;
                const FString Key = GuidString(Node->NodeGuid) + TEXT("|") + GuidString(Pin->PinId) + TEXT("|")
                    + GuidString(LinkedPin->GetOwningNode()->NodeGuid) + TEXT("|") + GuidString(LinkedPin->PinId);
                if (SeenLinks.Contains(Key)) continue;
                SeenLinks.Add(Key);

                FJsonObjectPtr Link = MakeShared<FJsonObject>();
                Link->SetStringField(TEXT("from_node"), GuidString(Node->NodeGuid));
                Link->SetStringField(TEXT("from_pin"), GuidString(Pin->PinId));
                Link->SetStringField(TEXT("to_node"), GuidString(LinkedPin->GetOwningNode()->NodeGuid));
                Link->SetStringField(TEXT("to_pin"), GuidString(LinkedPin->PinId));
                Links.Add(Link);
            }
        }
    }
    Links.Sort([](const FJsonObjectPtr& Left, const FJsonObjectPtr& Right)
    {
        return Left->GetStringField(TEXT("from_node")) + Left->GetStringField(TEXT("from_pin"))
            + Left->GetStringField(TEXT("to_node")) + Left->GetStringField(TEXT("to_pin"))
            < Right->GetStringField(TEXT("from_node")) + Right->GetStringField(TEXT("from_pin"))
            + Right->GetStringField(TEXT("to_node")) + Right->GetStringField(TEXT("to_pin"));
    });
    Json->SetArrayField(TEXT("links"), ObjectArray(Links));
    return Json;
}

FString AssetKind(const UObject* Asset)
{
    if (Asset->IsA<UWidgetBlueprint>()) return TEXT("WidgetBlueprint");
    if (Asset->IsA<UBlueprint>()) return TEXT("Blueprint");
    if (Asset->IsA<UUserDefinedEnum>()) return TEXT("Enum");
    if (Asset->IsA<UUserDefinedStruct>()) return TEXT("Struct");
    return TEXT("Unsupported");
}

FString AssetKind(const FAssetData& Asset)
{
    const FString ClassName = Asset.AssetClass.ToString();
    if (ClassName.Equals(TEXT("WidgetBlueprint"), ESearchCase::IgnoreCase)) return TEXT("WidgetBlueprint");
    if (ClassName.Equals(TEXT("UserDefinedEnum"), ESearchCase::IgnoreCase)) return TEXT("Enum");
    if (ClassName.Equals(TEXT("UserDefinedStruct"), ESearchCase::IgnoreCase)) return TEXT("Struct");
    return TEXT("Blueprint");
}

FJsonObjectPtr AssetIdentity(const UObject* Asset)
{
    FJsonObjectPtr Json = MakeShared<FJsonObject>();
    Json->SetStringField(TEXT("package_path"), Asset->GetOutermost()->GetName());
    Json->SetStringField(TEXT("object_path"), Asset->GetPathName());
    Json->SetStringField(TEXT("name"), Asset->GetName());
    Json->SetStringField(TEXT("kind"), AssetKind(Asset));
    Json->SetStringField(TEXT("class_path"), Asset->GetClass()->GetPathName());
    return Json;
}

FString AssetClassPath(const FAssetData& Asset)
{
    if (const UClass* Class = FindObject<UClass>(ANY_PACKAGE, *Asset.AssetClass.ToString()))
    {
        return Class->GetPathName();
    }
    return Asset.AssetClass.ToString();
}

FJsonObjectPtr AssetIdentity(const FAssetData& Asset)
{
    FJsonObjectPtr Json = MakeShared<FJsonObject>();
    Json->SetStringField(TEXT("package_path"), Asset.PackageName.ToString());
    Json->SetStringField(TEXT("object_path"), Asset.ObjectPath.ToString());
    Json->SetStringField(TEXT("name"), Asset.AssetName.ToString());
    Json->SetStringField(TEXT("kind"), AssetKind(Asset));
    Json->SetStringField(TEXT("class_path"), AssetClassPath(Asset));
    return Json;
}

void AddBlueprintFields(FJsonObjectPtr AssetJson, UBlueprint* Blueprint, const FString& GraphFilter)
{
    AssetJson->SetStringField(TEXT("parent_class_path"), ObjectPath(Blueprint->ParentClass));

    TArray<FString> Interfaces;
    for (const FBPInterfaceDescription& Interface : Blueprint->ImplementedInterfaces)
    {
        if (Interface.Interface)
        {
            Interfaces.Add(Interface.Interface->GetPathName());
        }
    }
    Interfaces.Sort();
    AssetJson->SetArrayField(TEXT("interfaces"), StringArray(Interfaces));

    TArray<FJsonObjectPtr> Variables;
    for (const FBPVariableDescription& Variable : Blueprint->NewVariables)
    {
        Variables.Add(VariableJson(Variable, Blueprint));
    }
    AssetJson->SetArrayField(TEXT("variables"), ObjectArray(Variables));

    TArray<FJsonObjectPtr> Components;
    if (Blueprint->SimpleConstructionScript)
    {
        for (const USCS_Node* Node : Blueprint->SimpleConstructionScript->GetAllNodes())
        {
            if (!Node) continue;
            FJsonObjectPtr Component = MakeShared<FJsonObject>();
            Component->SetStringField(TEXT("name"), Node->GetVariableName().ToString());
            Component->SetStringField(TEXT("class_path"), ObjectPath(Node->ComponentClass));
            Component->SetStringField(TEXT("template_path"), ObjectPath(Node->ComponentTemplate));
            Component->SetStringField(TEXT("parent_name"), Node->ParentComponentOrVariableName.ToString());
            Component->SetStringField(TEXT("attach_to"), Node->AttachToName.ToString());
            Component->SetStringField(TEXT("id"), GuidString(Node->VariableGuid));
            Components.Add(Component);
        }
    }
    AssetJson->SetArrayField(TEXT("components"), ObjectArray(Components));

    TArray<UEdGraph*> Graphs;
    TSet<UEdGraph*> SeenGraphs;
    auto AppendGraphs = [&Graphs, &SeenGraphs](const TArray<UEdGraph*>& Candidates)
    {
        for (UEdGraph* Graph : Candidates)
        {
            if (Graph && !SeenGraphs.Contains(Graph))
            {
                SeenGraphs.Add(Graph);
                Graphs.Add(Graph);
            }
        }
    };
    AppendGraphs(Blueprint->UbergraphPages);
    AppendGraphs(Blueprint->FunctionGraphs);
    AppendGraphs(Blueprint->MacroGraphs);
    AppendGraphs(Blueprint->DelegateSignatureGraphs);
    for (const FBPInterfaceDescription& Interface : Blueprint->ImplementedInterfaces)
    {
        AppendGraphs(Interface.Graphs);
    }

    TArray<FJsonObjectPtr> AvailableGraphs;
    for (const UEdGraph* Graph : Graphs)
    {
        FJsonObjectPtr GraphSummary = MakeShared<FJsonObject>();
        GraphSummary->SetStringField(TEXT("name"), Graph->GetName());
        GraphSummary->SetStringField(TEXT("kind"), GraphKind(Blueprint, Graph));
        AvailableGraphs.Add(GraphSummary);
    }
    AssetJson->SetArrayField(TEXT("available_graphs"), ObjectArray(AvailableGraphs));

    TArray<FJsonObjectPtr> GraphObjects;
    for (const UEdGraph* Graph : Graphs)
    {
        if (GraphFilter.IsEmpty() || Graph->GetName().Equals(GraphFilter, ESearchCase::IgnoreCase))
        {
            GraphObjects.Add(GraphJson(Blueprint, Graph));
        }
    }
    AssetJson->SetArrayField(TEXT("graphs"), ObjectArray(GraphObjects));

    if (UBaseWidgetBlueprint* WidgetBlueprintBase = Cast<UBaseWidgetBlueprint>(Blueprint))
    {
        TArray<FJsonObjectPtr> Widgets;
        if (WidgetBlueprintBase->WidgetTree)
        {
            TArray<UWidget*> WidgetObjects;
            WidgetBlueprintBase->WidgetTree->GetAllWidgets(WidgetObjects);
            for (const UWidget* Widget : WidgetObjects)
            {
                FJsonObjectPtr WidgetJson = MakeShared<FJsonObject>();
                WidgetJson->SetStringField(TEXT("name"), Widget->GetName());
                WidgetJson->SetStringField(TEXT("class_path"), Widget->GetClass()->GetPathName());
                WidgetJson->SetStringField(TEXT("parent"), Widget->GetParent() ? Widget->GetParent()->GetName() : FString());
                WidgetJson->SetBoolField(TEXT("is_variable"), Widget->bIsVariable);
                Widgets.Add(WidgetJson);
            }
        }
        AssetJson->SetArrayField(TEXT("widget_tree"), ObjectArray(Widgets));

        TArray<FJsonObjectPtr> Bindings;
        TArray<FJsonObjectPtr> Animations;
        if (const UWidgetBlueprint* WidgetBlueprint = Cast<UWidgetBlueprint>(Blueprint))
        {
            for (const FDelegateEditorBinding& Binding : WidgetBlueprint->Bindings)
            {
                FJsonObjectPtr BindingJson = MakeShared<FJsonObject>();
                BindingJson->SetStringField(TEXT("object"), Binding.ObjectName);
                BindingJson->SetStringField(TEXT("property"), Binding.PropertyName.ToString());
                BindingJson->SetStringField(TEXT("function"), Binding.FunctionName.ToString());
                BindingJson->SetStringField(TEXT("source_property"), Binding.SourceProperty.ToString());
                BindingJson->SetStringField(TEXT("member_id"), GuidString(Binding.MemberGuid));
                BindingJson->SetNumberField(TEXT("kind"), static_cast<int32>(Binding.Kind));
                Bindings.Add(BindingJson);
            }
            for (const UWidgetAnimation* Animation : WidgetBlueprint->Animations)
            {
                if (!Animation) continue;
                FJsonObjectPtr AnimationJson = MakeShared<FJsonObject>();
                AnimationJson->SetStringField(TEXT("name"), Animation->GetName());
                AnimationJson->SetStringField(TEXT("path"), Animation->GetPathName());
                AnimationJson->SetNumberField(TEXT("start_time"), Animation->GetStartTime());
                AnimationJson->SetNumberField(TEXT("end_time"), Animation->GetEndTime());
                TArray<FJsonObjectPtr> AnimationBindings;
                for (const FWidgetAnimationBinding& Binding : Animation->GetBindings())
                {
                    FJsonObjectPtr BindingJson = MakeShared<FJsonObject>();
                    BindingJson->SetStringField(TEXT("widget"), Binding.WidgetName.ToString());
                    BindingJson->SetStringField(TEXT("slot_widget"), Binding.SlotWidgetName.ToString());
                    BindingJson->SetStringField(TEXT("animation_id"), GuidString(Binding.AnimationGuid));
                    BindingJson->SetBoolField(TEXT("root"), Binding.bIsRootWidget);
                    AnimationBindings.Add(BindingJson);
                }
                AnimationJson->SetArrayField(TEXT("bindings"), ObjectArray(AnimationBindings));
                Animations.Add(AnimationJson);
            }
        }
        AssetJson->SetArrayField(TEXT("bindings"), ObjectArray(Bindings));
        AssetJson->SetArrayField(TEXT("animations"), ObjectArray(Animations));
    }
}

void AddEnumFields(FJsonObjectPtr AssetJson, const UUserDefinedEnum* Enum)
{
    TArray<FJsonObjectPtr> Values;
    for (int32 Index = 0; Index < Enum->NumEnums() - 1; ++Index)
    {
        FJsonObjectPtr Value = MakeShared<FJsonObject>();
        Value->SetStringField(TEXT("name"), Enum->GetNameStringByIndex(Index));
        Value->SetStringField(TEXT("display_name"), Enum->GetDisplayNameTextByIndex(Index).ToString());
        Value->SetNumberField(TEXT("value"), Enum->GetValueByIndex(Index));
        Values.Add(Value);
    }
    AssetJson->SetArrayField(TEXT("values"), ObjectArray(Values));
}

void AddStructFields(FJsonObjectPtr AssetJson, const UUserDefinedStruct* Struct)
{
    TArray<FJsonObjectPtr> Fields;
    for (TFieldIterator<FProperty> PropertyIt(Struct); PropertyIt; ++PropertyIt)
    {
        const FProperty* Property = *PropertyIt;
        FJsonObjectPtr Field = MakeShared<FJsonObject>();
        Field->SetStringField(TEXT("name"), Property->GetName());
        Field->SetObjectField(TEXT("type"), PropertyTypeJson(Property));
        FString DefaultValue;
        if (Struct->GetDefaultInstance())
        {
            Property->ExportText_InContainer(0, DefaultValue, Struct->GetDefaultInstance(), Struct->GetDefaultInstance(), nullptr, PPF_None);
        }
        Field->SetStringField(TEXT("default_value"), DefaultValue);
        Fields.Add(Field);
    }
    AssetJson->SetArrayField(TEXT("fields"), ObjectArray(Fields));
}

FJsonObjectPtr Document(const FString& Operation)
{
    FJsonObjectPtr Root = MakeShared<FJsonObject>();
    Root->SetNumberField(TEXT("schema_version"), SchemaVersion);
    Root->SetStringField(TEXT("operation"), Operation);
    return Root;
}

bool SaveDocument(const FJsonObjectPtr& Root, const FString& OutputPath)
{
    FString Json;
    TSharedRef<TJsonWriter<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>> Writer =
        TJsonWriterFactory<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>::Create(&Json);
    if (!FJsonSerializer::Serialize(Root.ToSharedRef(), Writer))
    {
        return false;
    }
    IFileManager::Get().MakeDirectory(*FPaths::GetPath(OutputPath), true);
    return FFileHelper::SaveStringToFile(Json, *OutputPath, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
}

bool IsSupported(const UObject* Object)
{
    return Object && (Object->IsA<UBlueprint>() || Object->IsA<UUserDefinedEnum>() || Object->IsA<UUserDefinedStruct>());
}

TSet<FName> SupportedAssetClasses(IAssetRegistry& Registry)
{
    TSet<FName> Classes;
    TArray<FName> BaseClasses;
    BaseClasses.Add(UBlueprint::StaticClass()->GetFName());
    Registry.GetDerivedClassNames(BaseClasses, TSet<FName>(), Classes);
    Classes.Add(UBlueprint::StaticClass()->GetFName());
    Classes.Add(UUserDefinedEnum::StaticClass()->GetFName());
    Classes.Add(UUserDefinedStruct::StaticClass()->GetFName());
    return Classes;
}

bool ResolveAssetData(IAssetRegistry& Registry, const FString& Target, FAssetData& OutAsset)
{
    if (Target.Contains(TEXT(".")))
    {
        OutAsset = Registry.GetAssetByObjectPath(FName(*Target));
        if (OutAsset.IsValid()) return true;
    }

    FString PackagePath = Target;
    int32 DotIndex = INDEX_NONE;
    if (PackagePath.FindChar(TEXT('.'), DotIndex))
    {
        PackagePath.LeftInline(DotIndex);
    }
    TArray<FAssetData> Assets;
    Registry.GetAssetsByPackageName(FName(*PackagePath), Assets);
    if (Assets.Num() == 0) return false;

    const TSet<FName> SupportedClasses = SupportedAssetClasses(Registry);
    for (const FAssetData& Asset : Assets)
    {
        if (SupportedClasses.Contains(Asset.AssetClass))
        {
            OutAsset = Asset;
            return true;
        }
    }
    OutAsset = Assets[0];
    return true;
}

int32 RunInspect(IAssetRegistry& Registry, const FString& Target, const FString& GraphFilter, const FString& OutputPath)
{
    FAssetData AssetData;
    if (!ResolveAssetData(Registry, Target, AssetData))
    {
        UE_LOG(LogTemp, Error, TEXT("Asset not found: %s"), *Target);
        return 3;
    }
    UObject* Asset = AssetData.GetAsset();
    if (!IsSupported(Asset))
    {
        UE_LOG(LogTemp, Error, TEXT("Unsupported asset type: %s"), *AssetData.AssetClass.ToString());
        return 3;
    }

    FJsonObjectPtr Root = Document(TEXT("inspect"));
    FJsonObjectPtr AssetJson = AssetIdentity(Asset);
    if (UBlueprint* Blueprint = Cast<UBlueprint>(Asset))
    {
        AddBlueprintFields(AssetJson, Blueprint, GraphFilter);
    }
    else if (const UUserDefinedEnum* Enum = Cast<UUserDefinedEnum>(Asset))
    {
        AddEnumFields(AssetJson, Enum);
    }
    else if (const UUserDefinedStruct* Struct = Cast<UUserDefinedStruct>(Asset))
    {
        AddStructFields(AssetJson, Struct);
    }
    Root->SetObjectField(TEXT("asset"), AssetJson);
    if (!SaveDocument(Root, OutputPath))
    {
        UE_LOG(LogTemp, Error, TEXT("Failed to write: %s"), *OutputPath);
        return 1;
    }
    return 0;
}

int32 RunFind(IAssetRegistry& Registry, const FString& Query, const FString& Kind, int32 Limit, const FString& OutputPath)
{
    const TSet<FName> SupportedClasses = SupportedAssetClasses(Registry);
    TArray<FAssetData> Assets;
    Registry.GetAssetsByPath(FName(TEXT("/Game")), Assets, true);
    Assets.Sort([](const FAssetData& Left, const FAssetData& Right)
    {
        return Left.ObjectPath.LexicalLess(Right.ObjectPath);
    });

    TArray<FJsonObjectPtr> Results;
    for (const FAssetData& Asset : Assets)
    {
        if (!SupportedClasses.Contains(Asset.AssetClass)) continue;
        if (!Asset.AssetName.ToString().Contains(Query, ESearchCase::IgnoreCase)) continue;
        if (!Kind.IsEmpty() && !AssetKind(Asset).Equals(Kind, ESearchCase::IgnoreCase)) continue;
        Results.Add(AssetIdentity(Asset));
        if (Results.Num() >= Limit) break;
    }

    FJsonObjectPtr Root = Document(TEXT("find"));
    Root->SetStringField(TEXT("query"), Query);
    Root->SetArrayField(TEXT("results"), ObjectArray(Results));
    if (!SaveDocument(Root, OutputPath)) return 1;
    return 0;
}

struct FRelationType
{
    const TCHAR* Name;
    UE::AssetRegistry::EDependencyCategory Category;
    UE::AssetRegistry::FDependencyQuery Query;
};

int32 RunRefs(IAssetRegistry& Registry, const FString& Target, bool bReverse, const FString& Kind, int32 Limit, const FString& OutputPath)
{
    FAssetData SourceData;
    if (!ResolveAssetData(Registry, Target, SourceData))
    {
        UE_LOG(LogTemp, Error, TEXT("Asset not found: %s"), *Target);
        return 3;
    }

    const FRelationType Types[] = {
        {TEXT("Hard"), UE::AssetRegistry::EDependencyCategory::Package,
            UE::AssetRegistry::FDependencyQuery(UE::AssetRegistry::EDependencyQuery::Hard)},
        {TEXT("Soft"), UE::AssetRegistry::EDependencyCategory::Package,
            UE::AssetRegistry::FDependencyQuery(UE::AssetRegistry::EDependencyQuery::Soft)},
        {TEXT("SearchableName"), UE::AssetRegistry::EDependencyCategory::SearchableName,
            UE::AssetRegistry::FDependencyQuery()},
        {TEXT("HardManage"), UE::AssetRegistry::EDependencyCategory::Manage,
            UE::AssetRegistry::FDependencyQuery(UE::AssetRegistry::EDependencyQuery::Direct)},
        {TEXT("SoftManage"), UE::AssetRegistry::EDependencyCategory::Manage,
            UE::AssetRegistry::FDependencyQuery(UE::AssetRegistry::EDependencyQuery::Indirect)},
    };
    TMap<FName, TSet<FString>> Relations;
    for (const FRelationType& Type : Types)
    {
        if (!Kind.IsEmpty() && !Kind.Equals(Type.Name, ESearchCase::IgnoreCase)) continue;
        TArray<FName> Packages;
        if (bReverse)
        {
            Registry.GetReferencers(SourceData.PackageName, Packages, Type.Category, Type.Query);
        }
        else
        {
            Registry.GetDependencies(SourceData.PackageName, Packages, Type.Category, Type.Query);
        }
        for (FName Package : Packages)
        {
            Relations.FindOrAdd(Package).Add(Type.Name);
        }
    }

    TArray<FName> Packages;
    Relations.GetKeys(Packages);
    Packages.Sort(FNameLexicalLess());
    TArray<FJsonObjectPtr> Results;
    for (FName Package : Packages)
    {
        FJsonObjectPtr Result = MakeShared<FJsonObject>();
        TArray<FAssetData> Assets;
        Registry.GetAssetsByPackageName(Package, Assets);
        if (Assets.Num() > 0)
        {
            Assets.Sort([](const FAssetData& Left, const FAssetData& Right)
            {
                return Left.ObjectPath.LexicalLess(Right.ObjectPath);
            });
            Result->SetObjectField(TEXT("asset"), AssetIdentity(Assets[0]));
        }
        else
        {
            FJsonObjectPtr Identity = MakeShared<FJsonObject>();
            Identity->SetStringField(TEXT("package_path"), Package.ToString());
            Identity->SetStringField(TEXT("object_path"), FString());
            Identity->SetStringField(TEXT("name"), FPackageName::GetShortName(Package));
            Identity->SetStringField(TEXT("kind"), TEXT("Package"));
            Identity->SetStringField(TEXT("class_path"), FString());
            Result->SetObjectField(TEXT("asset"), Identity);
        }
        TArray<FString> RelationKinds = Relations[Package].Array();
        RelationKinds.Sort();
        Result->SetArrayField(TEXT("kinds"), StringArray(RelationKinds));
        Results.Add(Result);
        if (Results.Num() >= Limit) break;
    }

    FJsonObjectPtr Root = Document(TEXT("refs"));
    Root->SetObjectField(TEXT("source"), AssetIdentity(SourceData));
    Root->SetStringField(TEXT("direction"), bReverse ? TEXT("referencers") : TEXT("dependencies"));
    Root->SetArrayField(TEXT("results"), ObjectArray(Results));
    if (!SaveDocument(Root, OutputPath)) return 1;
    return 0;
}
}

UN2CBlueprintCommandlet::UN2CBlueprintCommandlet()
{
    IsClient = false;
    IsServer = false;
    IsEditor = true;
    LogToConsole = true;
}

int32 UN2CBlueprintCommandlet::Main(const FString& Params)
{
    FString Operation;
    FString Target;
    FString OutputPath;
    FString GraphFilter;
    FString Kind;
    int32 Limit = 50;
    bool bReverse = false;
    FParse::Value(*Params, TEXT("operation="), Operation);
    FParse::Value(*Params, TEXT("target="), Target);
    FParse::Value(*Params, TEXT("output="), OutputPath);
    FParse::Value(*Params, TEXT("graph="), GraphFilter);
    FParse::Value(*Params, TEXT("kind="), Kind);
    FParse::Value(*Params, TEXT("limit="), Limit);
    FParse::Bool(*Params, TEXT("reverse="), bReverse);

    Operation = Operation.ToLower();
    Limit = FMath::Clamp(Limit, 1, 10000);
    if (Operation.IsEmpty() || Target.IsEmpty() || OutputPath.IsEmpty())
    {
        UE_LOG(LogTemp, Error, TEXT("Required arguments: -operation=<inspect|find|refs> -target=<value> -output=<file>"));
        return 1;
    }

    FAssetRegistryModule& AssetRegistryModule = FModuleManager::LoadModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry"));
    IAssetRegistry& Registry = AssetRegistryModule.Get();
    Registry.SearchAllAssets(true);

    if (Operation == TEXT("inspect")) return RunInspect(Registry, Target, GraphFilter, OutputPath);
    if (Operation == TEXT("find")) return RunFind(Registry, Target, Kind, Limit, OutputPath);
    if (Operation == TEXT("refs")) return RunRefs(Registry, Target, bReverse, Kind, Limit, OutputPath);

    UE_LOG(LogTemp, Error, TEXT("Unknown operation: %s"), *Operation);
    return 1;
}
