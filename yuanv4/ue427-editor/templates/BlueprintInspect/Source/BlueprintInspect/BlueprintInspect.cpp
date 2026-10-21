#include "BlueprintInspect.h"
#include "Blueprint/WidgetTree.h"
#include "Blueprint/UserWidget.h"
#include "Blueprint/WidgetBlueprintGeneratedClass.h"
#include "Components/TextBlock.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "EdGraph/EdGraph.h"
#include "EdGraph/EdGraphPin.h"
#include "EdGraphSchema_K2.h"
#include "Engine/Blueprint.h"
#include "Engine/BlueprintGeneratedClass.h"
#include "GameFramework/Actor.h"
#include "K2Node_CustomEvent.h"
#include "K2Node_Event.h"
#include "K2Node_CallFunction.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "Json.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "UObject/Package.h"
#include "UObject/UnrealType.h"
#include "WidgetBlueprint.h"

namespace
{
const TCHAR* ActorPackage = TEXT("/Game/SkillSmoke/BP_SkillSmoke");
const TCHAR* WidgetPackage = TEXT("/Game/SkillSmoke/WBP_SkillSmoke");

FString Filename(const TCHAR* Package)
{
    return FPackageName::LongPackageNameToFilename(Package, FPackageName::GetAssetPackageExtension());
}

bool Save(UBlueprint* BP)
{
    const FString File = Filename(*BP->GetOutermost()->GetName());
    IFileManager::Get().MakeDirectory(*FPaths::GetPath(File), true);
    return UPackage::SavePackage(BP->GetOutermost(), BP, RF_Public | RF_Standalone, *File,
                                GError, nullptr, false, true, SAVE_NoError);
}

bool Compile(UBlueprint* BP)
{
    FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(BP);
    FKismetEditorUtilities::CompileBlueprint(BP);
    return BP->Status != BS_Error && BP->GeneratedClass != nullptr;
}

bool Verify(UBlueprint* BP, UWidgetBlueprint* Widget, TSharedRef<FJsonObject> Report, FString& Error)
{
    if (!BP || !Widget || BP->ParentClass != AActor::StaticClass() ||
        Widget->ParentClass != UUserWidget::StaticClass())
    { Error = TEXT("Missing fixture Blueprint or wrong parent class"); return false; }
    UK2Node_CustomEvent* Custom = nullptr;
    UK2Node_Event* BeginNode = nullptr;
    UK2Node_CallFunction* PrintNode = nullptr;
    int32 PrintCount = 0;
    int32 BeginPlayCount = 0;
    int32 CustomCount = 0;
    TArray<UEdGraph*> Graphs;
    BP->GetAllGraphs(Graphs);
    TArray<TSharedPtr<FJsonValue>> Nodes;
    for (UEdGraph* Graph : Graphs)
    {
        for (UEdGraphNode* Node : Graph->Nodes)
        {
            TSharedRef<FJsonObject> Item = MakeShared<FJsonObject>();
            Item->SetStringField(TEXT("graph"), Graph->GetName());
            Item->SetStringField(TEXT("node"), Node->GetName());
            Item->SetStringField(TEXT("class"), Node->GetClass()->GetPathName());
            TArray<TSharedPtr<FJsonValue>> Pins;
            for (UEdGraphPin* Pin : Node->Pins)
            {
                if (!Pin) continue;
                TSharedRef<FJsonObject> P = MakeShared<FJsonObject>();
                P->SetStringField(TEXT("name"), Pin->PinName.ToString());
                P->SetStringField(TEXT("category"), Pin->PinType.PinCategory.ToString());
                P->SetStringField(TEXT("direction"), Pin->Direction == EGPD_Output ? TEXT("output") : TEXT("input"));
                Pins.Add(MakeShared<FJsonValueObject>(P));
            }
            Item->SetArrayField(TEXT("pins"), Pins);
            Nodes.Add(MakeShared<FJsonValueObject>(Item));
            if (UK2Node_CustomEvent* Event = Cast<UK2Node_CustomEvent>(Node))
            {
                if (Graph->GetFName() == TEXT("SkillEventGraph") && Event->GetFName() == TEXT("SkillCustomEvent") &&
                    Event->CustomFunctionName == TEXT("SkillEvent")) { Custom = Event; ++CustomCount; }
            }
            else if (UK2Node_Event* BaseEvent = Cast<UK2Node_Event>(Node))
            {
                if (Graph->GetFName() == TEXT("SkillEventGraph") && BaseEvent->GetFName() == TEXT("SkillBeginPlay") &&
                    BaseEvent->EventReference.GetMemberName() == TEXT("ReceiveBeginPlay")) { ++BeginPlayCount; BeginNode = BaseEvent; }
            }
            if (UK2Node_CallFunction* Call = Cast<UK2Node_CallFunction>(Node))
            {
                if (Graph->GetFName() == TEXT("SkillEventGraph") && Call->GetFName() == TEXT("SkillPrint") &&
                    Call->FunctionReference.GetMemberName() == TEXT("PrintString")) { PrintNode = Call; ++PrintCount; }
            }
        }
    }
    Report->SetArrayField(TEXT("nodes"), Nodes);
    UEdGraphPin* Value = Custom ? Custom->FindPin(TEXT("Value"), EGPD_Output) : nullptr;
    UFunction* Function = BP->GeneratedClass ? BP->GeneratedClass->FindFunctionByName(TEXT("SkillEvent")) : nullptr;
    FIntProperty* Parameter = Function ? FindFProperty<FIntProperty>(Function, TEXT("Value")) : nullptr;
    if (BeginPlayCount != 1 || CustomCount != 1 || !Value || Value->PinType.PinCategory != UEdGraphSchema_K2::PC_Int ||
        Value->PinType.ContainerType != EPinContainerType::None || !Function || Function->NumParms != 1 ||
        !Parameter || !Parameter->HasAnyPropertyFlags(CPF_Parm))
    { Error = TEXT("Actor graph/event int output pin or compiled function signature mismatch"); return false; }
    UEdGraphPin* ExecOut = BeginNode ? BeginNode->FindPin(UEdGraphSchema_K2::PN_Then, EGPD_Output) : nullptr;
    UEdGraphPin* ExecIn = PrintNode ? PrintNode->FindPin(UEdGraphSchema_K2::PN_Execute, EGPD_Input) : nullptr;
    UFunction* SkillFunction = BP->GeneratedClass ? BP->GeneratedClass->FindFunctionByName(TEXT("SkillFunction")) : nullptr;
    const FBPVariableDescription* Lookup = BP->NewVariables.FindByPredicate([](const FBPVariableDescription& V) { return V.VarName == TEXT("SkillLookup"); });
    if (PrintCount != 1 || !ExecOut || !ExecIn || ExecOut->LinkedTo.Num() != 1 || ExecIn->LinkedTo.Num() != 1 ||
        !ExecOut->LinkedTo.Contains(ExecIn) || !ExecIn->LinkedTo.Contains(ExecOut) ||
        !SkillFunction || SkillFunction->NumParms != 0 || !Lookup || Lookup->VarType.ContainerType != EPinContainerType::Map ||
        Lookup->VarType.PinCategory != UEdGraphSchema_K2::PC_Name || Lookup->VarType.PinValueType.TerminalCategory != UEdGraphSchema_K2::PC_String)
    { Error = TEXT("Fixture reciprocal exec connection, SkillFunction or name-to-string map mismatch"); return false; }
    Report->SetStringField(TEXT("connection"), TEXT("SkillBeginPlay.then <-> SkillPrint.execute; exactly one reciprocal link on each pin"));
    UTextBlock* Text = Widget->WidgetTree ? Cast<UTextBlock>(Widget->WidgetTree->FindWidget(TEXT("SkillText"))) : nullptr;
    UCanvasPanel* Root = Widget->WidgetTree ? Cast<UCanvasPanel>(Widget->WidgetTree->RootWidget) : nullptr;
    UTextBlock* Other = Widget->WidgetTree ? Cast<UTextBlock>(Widget->WidgetTree->FindWidget(TEXT("SkillOther"))) : nullptr;
    UCanvasPanelSlot* Slot = Text ? Cast<UCanvasPanelSlot>(Text->Slot) : nullptr;
    if (!Text || !Other || !Root || Root->GetChildrenCount()!=2 || Root->GetChildAt(0)!=Text || Root->GetChildAt(1)!=Other ||
        !Text->bIsVariable || Other->bIsVariable || !Slot || !Slot->GetAutoSize() || Slot->GetZOrder()!=3 ||
        Slot->GetPosition()!=FVector2D(12,34) || Text->GetText().ToString() != TEXT("SkillSmokeText") ||
        !FindFProperty<FObjectPropertyBase>(Widget->GeneratedClass,TEXT("SkillText")) ||
        !Widget->GeneratedClass || Widget->Status == BS_Error)
    { Error = TEXT("Widget named TextBlock/text/root or compiled class mismatch"); return false; }
    Report->SetStringField(TEXT("signature"), TEXT("SkillEvent(Value:int32); graph pin output and generated function CPF_Parm checked"));
    Report->SetStringField(TEXT("widget"), TEXT("Canvas root; SkillText/SkillOther child order, Canvas position/AutoSize/ZOrder, IsVariable/generated property and text checked; no rendering"));
    return true;
}
}

UBlueprintInspectCommandlet::UBlueprintInspectCommandlet()
{
    IsClient = false;
    IsServer = false;
    IsEditor = true;
    LogToConsole = true;
}

int32 UBlueprintInspectCommandlet::Main(const FString& Params)
{
    FString Mode, Output;
    FParse::Value(*Params, TEXT("Mode="), Mode);
    FParse::Value(*Params, TEXT("Output="), Output);
    FString ReportDir = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("SkillSmokeReports"));
    FPaths::NormalizeDirectoryName(ReportDir);
    FString FullOutput = FPaths::ConvertRelativePathToFull(Output);
    FPaths::NormalizeFilename(FullOutput);
    FPaths::CollapseRelativeDirectories(FullOutput);
    if (Output.IsEmpty() || FPaths::IsRelative(Output) || !FPaths::GetPath(FullOutput).Equals(ReportDir, ESearchCase::IgnoreCase) ||
        !FPaths::GetExtension(FullOutput).Equals(TEXT("json")) || IFileManager::Get().FileExists(*FullOutput))
    { UE_LOG(LogTemp, Error, TEXT("Output must be a NEW absolute .json directly in <host>/Saved/SkillSmokeReports")); return 2; }
    TSharedRef<FJsonObject> Report = MakeShared<FJsonObject>();
    TArray<TSharedPtr<FJsonValue>> Errors, Modified, Saved;
    FString Error, Marker;
    UBlueprint* BP = nullptr;
    UWidgetBlueprint* Widget = nullptr;
    const bool Allowed = FParse::Param(*Params, TEXT("DisposableHost")) &&
        FFileHelper::LoadFileToString(Marker, *(FPaths::ProjectDir() / TEXT("SkillSmokeHost.txt"))) &&
        Marker.TrimStartAndEnd() == TEXT("UE427_SKILL_SMOKE_DISPOSABLE");
    if (!Allowed) Error = TEXT("Requires disposable host marker and -DisposableHost; never run in production project");
    else if (Mode != TEXT("create") && Mode != TEXT("verify")) Error = TEXT("Mode must be create or verify");
    else if (Mode == TEXT("create"))
    {
        if (IFileManager::Get().FileExists(*Filename(ActorPackage)) || IFileManager::Get().FileExists(*Filename(WidgetPackage)))
            Error = TEXT("Fixture already exists; inspect partial state, do not retry create");
        else
        {
            BP = FKismetEditorUtilities::CreateBlueprint(AActor::StaticClass(), CreatePackage(ActorPackage),
                TEXT("BP_SkillSmoke"), BPTYPE_Normal, UBlueprint::StaticClass(), UBlueprintGeneratedClass::StaticClass());
            if (!BP) Error = TEXT("Actor Blueprint creation failed");
            else
            {
                Modified.Add(MakeShared<FJsonValueString>(ActorPackage));
                UEdGraph* Graph = FBlueprintEditorUtils::CreateNewGraph(BP, TEXT("SkillEventGraph"),
                    UEdGraph::StaticClass(), UEdGraphSchema_K2::StaticClass());
                FBlueprintEditorUtils::AddUbergraphPage(BP, Graph);
                UK2Node_Event* Begin = NewObject<UK2Node_Event>(Graph, TEXT("SkillBeginPlay"), RF_Transactional);
                Begin->EventReference.SetExternalMember(TEXT("ReceiveBeginPlay"), AActor::StaticClass());
                Begin->bOverrideFunction = true;
                Graph->AddNode(Begin, false, false);
                Begin->CreateNewGuid(); Begin->PostPlacedNewNode(); Begin->AllocateDefaultPins();
                UK2Node_CustomEvent* Event = NewObject<UK2Node_CustomEvent>(Graph, TEXT("SkillCustomEvent"), RF_Transactional);
                Event->CustomFunctionName = TEXT("SkillEvent");
                Graph->AddNode(Event, false, false);
                Event->CreateNewGuid(); Event->PostPlacedNewNode(); Event->AllocateDefaultPins();
                FEdGraphPinType Type;
                Type.PinCategory = UEdGraphSchema_K2::PC_Int;
                if (!Event->CreateUserDefinedPin(TEXT("Value"), Type, EGPD_Output)) Error = TEXT("Int event pin creation failed");
                if (Error.IsEmpty())
                {
                    UK2Node_CallFunction* Print = NewObject<UK2Node_CallFunction>(Graph, TEXT("SkillPrint"), RF_Transactional);
                    Print->SetFromFunction(UKismetSystemLibrary::StaticClass()->FindFunctionByName(TEXT("PrintString")));
                    Graph->AddNode(Print, false, false);
                    Print->CreateNewGuid(); Print->PostPlacedNewNode(); Print->AllocateDefaultPins();
                    UEdGraphPin* Out = Begin->FindPin(UEdGraphSchema_K2::PN_Then, EGPD_Output);
                    UEdGraphPin* In = Print->FindPin(UEdGraphSchema_K2::PN_Execute, EGPD_Input);
                    if (!Out || !In || !GetDefault<UEdGraphSchema_K2>()->TryCreateConnection(Out, In))
                        Error = TEXT("Fixture exec connection creation failed");
                    FEdGraphPinType MapType;
                    MapType.PinCategory = UEdGraphSchema_K2::PC_Name;
                    MapType.ContainerType = EPinContainerType::Map;
                    MapType.PinValueType.TerminalCategory = UEdGraphSchema_K2::PC_String;
                    if (!FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("SkillLookup"), MapType))
                        Error = TEXT("Fixture map variable creation failed");
                    UEdGraph* FunctionGraph = FBlueprintEditorUtils::CreateNewGraph(BP, TEXT("SkillFunction"),
                        UEdGraph::StaticClass(), UEdGraphSchema_K2::StaticClass());
                    FBlueprintEditorUtils::AddFunctionGraph<UFunction>(BP, FunctionGraph, true, nullptr);
                    if (Error.IsEmpty() && !Compile(BP)) Error = TEXT("Actor Blueprint compilation failed");
                }
            }
            if (Error.IsEmpty())
            {
                Widget = Cast<UWidgetBlueprint>(FKismetEditorUtilities::CreateBlueprint(UUserWidget::StaticClass(),
                    CreatePackage(WidgetPackage), TEXT("WBP_SkillSmoke"), BPTYPE_Normal,
                    UWidgetBlueprint::StaticClass(), UWidgetBlueprintGeneratedClass::StaticClass()));
                if (!Widget || !Widget->WidgetTree) Error = TEXT("Widget Blueprint/tree creation failed");
                else
                {
                    Modified.Add(MakeShared<FJsonValueString>(WidgetPackage));
                    UCanvasPanel* Root = Widget->WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(),TEXT("SkillRoot"));
                    Root->bIsVariable=false;
                    Widget->WidgetTree->RootWidget=Root;
                    UTextBlock* Text = Widget->WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("SkillText"));
                    Text->bIsVariable=true;
                    Text->SetText(FText::FromString(TEXT("SkillSmokeText")));
                    UCanvasPanelSlot* Slot=Root->AddChildToCanvas(Text);
                    Slot->SetPosition(FVector2D(12,34)); Slot->SetSize(FVector2D(100,25)); Slot->SetAutoSize(true); Slot->SetZOrder(3);
                    UTextBlock* Other=Widget->WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(),TEXT("SkillOther"));
                    Other->bIsVariable=false; Other->SetText(FText::FromString(TEXT("Second")));
                    Root->AddChildToCanvas(Other)->SetZOrder(5);
                    if (!Compile(Widget)) Error = TEXT("Widget Blueprint compilation failed");
                }
            }
            if (Error.IsEmpty() && Verify(BP, Widget, Report, Error))
            {
                if (Save(BP)) Saved.Add(MakeShared<FJsonValueString>(ActorPackage));
                else Error = TEXT("Actor package save failed");
                if (Error.IsEmpty())
                {
                    if (Save(Widget)) Saved.Add(MakeShared<FJsonValueString>(WidgetPackage));
                    else Error = TEXT("Widget package save failed (actor already saved)");
                }
            }
        }
    }
    else
    {
        BP = LoadObject<UBlueprint>(nullptr, TEXT("/Game/SkillSmoke/BP_SkillSmoke.BP_SkillSmoke"));
        Widget = LoadObject<UWidgetBlueprint>(nullptr, TEXT("/Game/SkillSmoke/WBP_SkillSmoke.WBP_SkillSmoke"));
        Verify(BP, Widget, Report, Error);
    }
    if (!Error.IsEmpty()) { Errors.Add(MakeShared<FJsonValueString>(Error)); UE_LOG(LogTemp, Error, TEXT("%s"), *Error); }
    Report->SetStringField(TEXT("schema"), TEXT("ue427-disposable-fixture-v2"));
    Report->SetBoolField(TEXT("requested_scope_complete"), Error.IsEmpty());
    Report->SetStringField(TEXT("status"), Error.IsEmpty() ? TEXT("ok") : TEXT("error"));
    Report->SetStringField(TEXT("mode"), Mode);
    Report->SetStringField(TEXT("verification"), Mode == TEXT("verify") ? TEXT("fresh process disk load; no saves") : TEXT("compiled in memory and explicitly saved; requires fresh verify process"));
    Report->SetArrayField(TEXT("errors"), Errors);
    Report->SetArrayField(TEXT("modified"), Modified);
    Report->SetArrayField(TEXT("saved"), Saved);
    FString Json;
    const TSharedRef<TJsonWriter<>> Writer = TJsonWriterFactory<>::Create(&Json);
    IFileManager::Get().MakeDirectory(*ReportDir, true);
    if (!FJsonSerializer::Serialize(Report, Writer) ||
        !FFileHelper::SaveStringToFile(Json, *FullOutput, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))
    { UE_LOG(LogTemp, Error, TEXT("Report write failed: %s"), *FullOutput); return 3; }
    return Error.IsEmpty() ? 0 : 1;
}
