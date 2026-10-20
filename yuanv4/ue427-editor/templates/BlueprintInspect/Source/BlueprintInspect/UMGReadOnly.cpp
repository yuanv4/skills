#include "UMGReadOnly.h"
#include "Blueprint/WidgetTree.h"
#include "Blueprint/WidgetBlueprintGeneratedClass.h"
#include "Components/Widget.h"
#include "Components/PanelWidget.h"
#include "Components/PanelSlot.h"
#include "Components/CanvasPanelSlot.h"
#include "WidgetBlueprint.h"
#include "UObject/UnrealType.h"

namespace
{
using FItems = TArray<TSharedPtr<FJsonValue>>;
using FObject = TSharedRef<FJsonObject>;
FString ObjPath(const UObject* O) { return O ? O->GetPathName() : FString(); }
void Append(FItems& A, FObject O) { A.Add(MakeShared<FJsonValueObject>(O)); }
void Str(FItems& A, const FString& S) { A.Add(MakeShared<FJsonValueString>(S)); }
// Explicit names only, no UObject-wide property iteration or recursive object export.
FObject Fields(UObject* O, const TArray<FName>& Names, FString& Error)
{
    FObject J=MakeShared<FJsonObject>();
    for (FName Name : Names)
    {
        FObject V=MakeShared<FJsonObject>();
        FProperty* P=O ? FindFProperty<FProperty>(O->GetClass(), Name) : nullptr;
        V->SetBoolField(TEXT("supported"), P != nullptr);
        if (P)
        {
            FString Value;
            P->ExportTextItem(Value, P->ContainerPtrToValuePtr<void>(O), nullptr, O, PPF_None);
            if (Value.Len() > 65536) { Error=TEXT("UMG allowlisted field exceeds 65536 characters"); break; }
            V->SetStringField(TEXT("value"), Value);
            V->SetStringField(TEXT("encoding"), TEXT("UE4.27 ExportText; FText display/localization export is not a complete localization contract"));
        }
        else V->SetStringField(TEXT("reason"), TEXT("field absent in current class/engine"));
        J->SetObjectField(Name.ToString(), V);
    }
    return J;
}
}
bool InspectUMG(UWidgetBlueprint* BP, TSharedRef<FJsonObject> Report, FString& Error)
{
    FObject U=MakeShared<FJsonObject>();
    Report->SetObjectField(TEXT("umg"), U);
    U->SetBoolField(TEXT("applicable"), BP != nullptr);
    U->SetBoolField(TEXT("tree_available"), BP && BP->WidgetTree);
    U->SetStringField(TEXT("scope"), TEXT("local designer tree, ordered panel children, Canvas layout, generated widget properties, editor property/delegate binding records; no foreign/inherited trees or animation semantics"));
    U->SetStringField(TEXT("root"), BP && BP->WidgetTree ? ObjPath(BP->WidgetTree->RootWidget) : FString());
    FItems Widgets, Generated, Bindings, Animations;
    if (BP)
    {
        TArray<UWidget*> All;
        if (BP->WidgetTree) BP->WidgetTree->GetAllWidgets(All);
        if (All.Num()>2000 || BP->Bindings.Num()>2000 || BP->Animations.Num()>512) { Error=TEXT("UMG widget/binding/animation limit exceeded"); return false; }
        TSet<FName> Names;
        for (UWidget* W : All)
        {
            if (!W || Names.Contains(W->GetFName())) { Error=TEXT("Null/duplicate widget name"); return false; }
            Names.Add(W->GetFName());
            FObject J=MakeShared<FJsonObject>();
            J->SetStringField(TEXT("name"), W->GetName()); J->SetStringField(TEXT("path"), ObjPath(W));
            J->SetStringField(TEXT("class"), ObjPath(W->GetClass()));
            J->SetBoolField(TEXT("is_variable"), W->bIsVariable);
            J->SetStringField(TEXT("panel_parent"), ObjPath(W->GetParent()));
            FItems Children;
            UPanelWidget* Panel=Cast<UPanelWidget>(W);
            if (Panel) for (int32 I=0; I<Panel->GetChildrenCount(); ++I) Str(Children, ObjPath(Panel->GetChildAt(I)));
            J->SetArrayField(TEXT("children"), Children);
            J->SetBoolField(TEXT("is_panel"), Panel != nullptr);
            FObject Slot=MakeShared<FJsonObject>();
            Slot->SetBoolField(TEXT("present"), W->Slot != nullptr);
            Slot->SetStringField(TEXT("class"), W->Slot ? ObjPath(W->Slot->GetClass()) : FString());
            Slot->SetStringField(TEXT("parent"), W->Slot ? ObjPath(W->Slot->Parent) : FString());
            Slot->SetStringField(TEXT("content"), W->Slot ? ObjPath(W->Slot->Content) : FString());
            Slot->SetStringField(TEXT("path"), ObjPath(W->Slot));
            const bool Canvas=Cast<UCanvasPanelSlot>(W->Slot)!=nullptr;
            Slot->SetBoolField(TEXT("values_supported"), Canvas || !W->Slot);
            Slot->SetObjectField(TEXT("values"), Fields(W->Slot, Canvas ? TArray<FName>{TEXT("LayoutData"),TEXT("bAutoSize"),TEXT("ZOrder")} : TArray<FName>{}, Error));
            if (W->Slot && !Canvas) Slot->SetStringField(TEXT("unsupported"),TEXT("non-Canvas slot values; comparison must reject or add a dedicated supported serializer"));
            if (UCanvasPanelSlot* C=Cast<UCanvasPanelSlot>(W->Slot)) Slot->SetNumberField(TEXT("z_order"), C->GetZOrder());
            J->SetObjectField(TEXT("slot"), Slot);
            TArray<FName> Props={TEXT("Visibility"),TEXT("bIsEnabled"),TEXT("RenderOpacity"),TEXT("RenderTransform"),TEXT("RenderTransformPivot"),TEXT("Clipping"),TEXT("ToolTipText")};
            const FString C=W->GetClass()->GetName();
            if (C==TEXT("TextBlock")) Props.Append({TEXT("Text"),TEXT("Font"),TEXT("ColorAndOpacity"),TEXT("ShadowOffset"),TEXT("ShadowColorAndOpacity"),TEXT("Justification"),TEXT("AutoWrapText"),TEXT("WrapTextAt"),TEXT("MinDesiredWidth"),TEXT("Margin")});
            else if (C==TEXT("Image")) Props.Append({TEXT("Brush"),TEXT("ColorAndOpacity")});
            else if (C==TEXT("ProgressBar")) Props.Append({TEXT("Percent"),TEXT("BarFillType"),TEXT("bIsMarquee"),TEXT("FillColorAndOpacity"),TEXT("WidgetStyle"),TEXT("BorderPadding")});
            else if (C==TEXT("Border")) Props.Append({TEXT("BrushColor"),TEXT("Background"),TEXT("Padding"),TEXT("HorizontalAlignment"),TEXT("VerticalAlignment"),TEXT("ContentColorAndOpacity")});
            else if (C==TEXT("SizeBox")) Props.Append({TEXT("WidthOverride"),TEXT("HeightOverride"),TEXT("bOverride_WidthOverride"),TEXT("bOverride_HeightOverride")});
            J->SetObjectField(TEXT("display"), Fields(W,Props,Error));
            J->SetStringField(TEXT("display_scope"),TEXT("common allowlist plus exact TextBlock/Image/ProgressBar/Border/SizeBox class allowlists; other class-specific fields unsupported"));
            Append(Widgets,J);
        }
        if (BP->GeneratedClass)
        {
            int32 Count=0;
            for (TFieldIterator<FObjectPropertyBase> It(BP->GeneratedClass, EFieldIteratorFlags::ExcludeSuper); It; ++It)
            {
                if (++Count>4096) { Error=TEXT("Generated object property limit exceeded"); return false; }
                if (!It->PropertyClass->IsChildOf(UWidget::StaticClass())) continue;
                FObject J=MakeShared<FJsonObject>();
                J->SetStringField(TEXT("name"),It->GetName()); J->SetStringField(TEXT("class"),ObjPath(It->PropertyClass));
                J->SetStringField(TEXT("property_path"),It->GetPathName());
                J->SetBoolField(TEXT("local_widget_found"),Names.Contains(It->GetFName()));
                J->SetStringField(TEXT("flags_hex"),FString::Printf(TEXT("%016llx"),static_cast<uint64>(It->GetPropertyFlags())));
                Append(Generated,J);
            }
        }
        for (const FDelegateEditorBinding& B : BP->Bindings)
        {
            if (B.SourcePath.Segments.Num()>128) { Error=TEXT("Binding path limit exceeded"); return false; }
            FObject J=MakeShared<FJsonObject>();
            J->SetStringField(TEXT("object_name"),B.ObjectName); J->SetStringField(TEXT("property_name"),B.PropertyName.ToString());
            J->SetStringField(TEXT("function_name"),B.FunctionName.ToString()); J->SetStringField(TEXT("source_property"),B.SourceProperty.ToString());
            J->SetStringField(TEXT("member_guid"),B.MemberGuid.ToString()); J->SetNumberField(TEXT("kind"),static_cast<int32>(B.Kind));
            FItems Segments;
            for (const FEditorPropertyPathSegment& S : B.SourcePath.Segments)
            {
                FObject V=MakeShared<FJsonObject>(); V->SetStringField(TEXT("struct"),ObjPath(S.GetStruct()));
                V->SetStringField(TEXT("member"),S.GetMemberName().ToString()); V->SetStringField(TEXT("guid"),S.GetMemberGuid().ToString()); Append(Segments,V);
            }
            J->SetArrayField(TEXT("source_path"),Segments); Append(Bindings,J);
        }
        // Names/count only; deliberately not an animation binding export.
        for (UObject* A : BP->Animations) Str(Animations,ObjPath(A));
    }
    U->SetBoolField(TEXT("generated_class_available"),BP && BP->GeneratedClass);
    U->SetArrayField(TEXT("widgets"),Widgets); U->SetArrayField(TEXT("generated_widget_properties"),Generated);
    U->SetArrayField(TEXT("editor_bindings"),Bindings); U->SetArrayField(TEXT("animation_paths_only"),Animations);
    U->SetStringField(TEXT("unsupported"),TEXT("animation bindings/tracks, runtime delegate state, named-slot attachment edges, inherited/foreign trees, non-Canvas slot values, non-allowlisted display fields, full Slate paint semantics"));
    return Error.IsEmpty();
}
