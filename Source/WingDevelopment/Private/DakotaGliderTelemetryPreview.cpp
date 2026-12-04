#include "DakotaGliderTelemetryWidget.h"
#include "WingHUDInput.h"

#if WITH_EDITOR
#include "Blueprint/WidgetTree.h"
#include "Components/TextBlock.h"
#include "Components/PanelWidget.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Framework/Application/SlateApplication.h"
#include "HAL/FileManager.h"
#include "ImageUtils.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/BufferArchive.h"
#include "Slate/WidgetRenderer.h"
#include "TextureResource.h"

// Explicit editor-only visual check: never runs during ordinary equip or in Shipping.
FString UDakotaGliderTelemetryWidget::RenderPreviews(UWorld* World,const FString& Directory)
{
    if(!World || !FSlateApplication::IsInitialized()) return TEXT("FAIL: editor world/Slate unavailable");
    IFileManager::Get().MakeDirectory(*Directory,true);
    auto* Widget=CreateWidget<UDakotaGliderTelemetryWidget>(World,StaticClass());
    if(!Widget) return TEXT("FAIL: widget creation");
    if(!Widget->EmblemTexture) return TEXT("FAIL: supplied emblem texture did not load");
    Widget->AddToRoot();
    TSharedRef<SWidget> Slate=Widget->TakeWidget();
    // The sRGB render target handles display conversion; skip the extra shader
    // gamma pass and preserve the resulting bytes in the review PNG.
    FWidgetRenderer Renderer(false,true);
    FWingTelemetryReadout Data;
    Data.Title=TEXT("Vector Wings");
    Data.Flying=true;
    Data.Vector=true;
    Data.Powered=true;
    Data.HasFuel=true;
    Data.Speed=54.4f;
    Data.VerticalSpeed=4.2f;
    Data.CrouchKey=TEXT("C");
    Data.JumpKey=TEXT("SPACE");Data.BoostKey=TEXT("L SHIFT");
    Data.PitchKeys=TEXT("W / S");Data.TurnKeys=TEXT("A / D");Data.MoveKeys=TEXT("W / A / S / D");
    const FString BindingChecks=WingHUDInput::RunChecks();
    FString Report=BindingChecks;
    bool Pass=BindingChecks.StartsWith(TEXT("PASS"));
    for(int32 Case=0;Case<11;++Case)
    {
        FString Name;
        float Width=480.f;
        switch(Case)
        {
        case 0: Name=TEXT("Flight-Fuel"); break;
        case 1: Name=TEXT("Hover-Grid"); Data.Hovering=true;Data.Grid=true;Data.GridDistance=.63f;Data.Speed=8.2f;Data.VerticalSpeed=-1.3f;break;
        case 2: Name=TEXT("Hover-Fuel");Data.Grid=false;break;
        case 3: Name=TEXT("Hover-NoPower-Narrow");Data.HasFuel=false;Width=300.f;
            Data.JumpKey=TEXT("NUM MULTIPLY");Data.CrouchKey=TEXT("RIGHT CONTROL");break;
        case 4: Name=TEXT("Flight-Unpowered");Data=FWingTelemetryReadout();Data.Title=TEXT("Mechanical Wings");
            Data.Flying=true;Data.Speed=78.f;Data.VerticalSpeed=-57.3f;
            Data.JumpKey=TEXT("SPACE");Data.CrouchKey=TEXT("C");Data.BoostKey=TEXT("L SHIFT");
            Data.PitchKeys=TEXT("W / S");Data.TurnKeys=TEXT("A / D");Data.MoveKeys=TEXT("W / A / S / D");break;
        case 5: Name=TEXT("Ready");Data.Title=TEXT("Vector Wings");Data.Flying=false;
            Data.Powered=true;Data.Vector=true;Data.HasFuel=true;Data.Speed=0;Data.VerticalSpeed=0;break;
        case 6: Name=TEXT("Flight-Boost-Narrow");Data.Flying=true;Data.Boosting=true;
            Data.Speed=135.2f;Data.VerticalSpeed=104.3f;Width=300.f;break;
        case 7: Name=TEXT("Flight-Minimum-Width");Width=260.f;break;
        case 8: Name=TEXT("Rebound-Flight");Data.Boosting=false;Data.Speed=54.4f;Data.VerticalSpeed=4.2f;
            Data.PitchKeys=TEXT("I / K");Data.TurnKeys=TEXT("J / L");Data.MoveKeys=TEXT("I / J / K / L");
            Data.JumpKey=TEXT("MOUSE 5");Data.CrouchKey=TEXT("R CTRL");Data.BoostKey=TEXT("R SHIFT");break;
        case 9: Name=TEXT("Rebound-Hover");Data.Hovering=true;Data.Grid=true;break;
        case 10: Name=TEXT("Bindings-Changed-While-Hovering");
            Data.JumpKey=TEXT("L CTRL + E");Data.MoveKeys=TEXT("UP / LEFT / DOWN / RIGHT");break;
        }
        Widget->UpdateReadout(Data,Width);
        UTextureRenderTarget2D* Target=nullptr;
        FVector2D Size;
        // Auto-wrapped text may resolve its height after the first arrangement.
        for(int32 Layout=0;Layout<3;++Layout)
        {
            Slate->SlatePrepass(1.f);
            Size=Slate->GetDesiredSize();
            Size.X=FMath::CeilToFloat(Size.X);Size.Y=FMath::CeilToFloat(Size.Y);
            Target=FWidgetRenderer::CreateTargetFor(Size*2.f,TF_Bilinear,true);
            Renderer.DrawWidget(Target,Slate,2.f,Size*2.f,0.f);
        }
        TArray<FColor> Pixels;
        FReadSurfaceDataFlags ReadFlags(RCM_UNorm);
        ReadFlags.SetLinearToGamma(false);
        const bool Read=Target && Target->GameThread_GetRenderTargetResource()->ReadPixels(Pixels,ReadFlags);
        TArray64<uint8> Bytes;
        if(Read) FImageUtils::PNGCompressImageArray(int32(Size.X*2),int32(Size.Y*2),Pixels,Bytes);
        if(!Read || !FFileHelper::SaveArrayToFile(Bytes,*FPaths::Combine(Directory,Name+TEXT(".png"))))
        {
            Pass=false;Report+=Name+TEXT(": render/export failed\n");continue;
        }
        const FGeometry& Root=Widget->GetCachedGeometry();
        Widget->WidgetTree->ForEachWidget([&](UWidget* Child)
        {
            auto* Text=Cast<UTextBlock>(Child);
            if(!Text || Text->GetText().IsEmpty()) return;
            for(UWidget* Parent=Child;Parent;Parent=Parent->GetParent())
                if(Parent->GetVisibility()==ESlateVisibility::Collapsed || Parent->GetVisibility()==ESlateVisibility::Hidden) return;
            const FGeometry& G=Child->GetCachedGeometry();
            const FVector2D Start=Root.AbsoluteToLocal(G.LocalToAbsolute(FVector2D::ZeroVector));
            const FVector2D End=Root.AbsoluteToLocal(G.LocalToAbsolute(G.GetLocalSize()));
            if(Start.X < -1 || Start.Y < -1 || End.X > Size.X+1 || End.Y > Size.Y+1)
            {
                Pass=false;
                Report+=FString::Printf(TEXT("%s: outside bounds: %s (%s -> %s)\n"),*Name,*Text->GetText().ToString(),*Start.ToString(),*End.ToString());
            }
        });
        Report+=FString::Printf(TEXT("%s: %.0f x %.0f\n"),*Name,Size.X,Size.Y);
    }
    Widget->RemoveFromRoot();
    return FString(Pass?TEXT("PASS\n"):TEXT("FAIL\n"))+Report;
}
#endif
