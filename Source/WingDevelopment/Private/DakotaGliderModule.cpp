#include "Modules/ModuleManager.h"
#include "WingDevelopmentLog.h"
#include "DakotaGliderMovement.h"
#include "DakotaGliderSettings.h"
#include "VectorHoverAnimInstance.h"
#include "WingAdaComponent.h"
#if !UE_BUILD_SHIPPING
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/FileHelper.h"
#include "HAL/PlatformMisc.h"
#include "Misc/CoreDelegates.h"
#endif
#include "Misc/Paths.h"
#include "HAL/FileManager.h"
#include "UObject/CoreRedirects.h"

DEFINE_LOG_CATEGORY(LogWingDevelopment);

class FWingDevelopmentModule : public FDefaultModuleImpl
{
public:
    virtual void StartupModule() override
    {
        // Migrate pre-public test saves to the new plugin mount and module.
        // Item/research asset leaf names and native class names stay stable.
        TArray<FCoreRedirect> Redirects;
        Redirects.Emplace(ECoreRedirectFlags::Type_Package,TEXT("/Script/DakotaGlider"),TEXT("/Script/WingDevelopment"));
        Redirects.Emplace(ECoreRedirectFlags::Type_Object,TEXT("/DakotaGlider/DakotaGlider.DakotaGlider"),TEXT("/WingDevelopment/WingDevelopment.WingDevelopment"));
        Redirects.Emplace(ECoreRedirectFlags::Type_Package,TEXT("/DakotaGlider/DakotaGlider"),TEXT("/WingDevelopment/WingDevelopment"));
        Redirects.Emplace(ECoreRedirectFlags::Type_Package|ECoreRedirectFlags::Option_MatchPrefix,TEXT("/DakotaGlider/"),TEXT("/WingDevelopment/"));
        FCoreRedirects::AddRedirectList(Redirects,TEXT("WingDevelopmentMigration"));
        UVectorHoverAnimInstance::RegisterLocomotionHook();
        UWingAdaComponent::RegisterQueueHook();

        // Preserve local display preferences without replacing an existing
        // configuration for the new identifier, and retain the original file.
        const FString OldConfig=FPaths::ProjectDir()/TEXT("Configs/DakotaGlider.cfg");
        const FString NewConfig=FPaths::ProjectDir()/TEXT("Configs/WingDevelopment.cfg");
        if(!IFileManager::Get().FileExists(*NewConfig) && IFileManager::Get().FileExists(*OldConfig))
        {
            const uint32 Result=IFileManager::Get().Copy(*NewConfig,*OldConfig,false);
            if(Result==COPY_OK)
            {
                UE_LOG(LogWingDevelopment,Verbose,TEXT("Legacy settings migration completed"));
            }
            else
            {
                UE_LOG(LogWingDevelopment,Warning,TEXT("Legacy settings migration failed; original settings retained"));
            }
        }
        // Native enum metadata is stripped in Shipping. Supply the labels at
        // runtime too, so SML's dropdown retains "In Flight" with its space.
        StaticEnum<EDakotaWingTextMode>()->SetEnumDisplayNameFn([](int32 Index)->FText
        {
            static const FText Labels[]={NSLOCTEXT("DakotaGlider","TextAlways","Always"),
                NSLOCTEXT("DakotaGlider","TextInFlight","In Flight"),NSLOCTEXT("DakotaGlider","TextNever","Never")};
            return Index>=0 && Index<UE_ARRAY_COUNT(Labels)?Labels[Index]:FText::GetEmpty();
        });
#if !UE_BUILD_SHIPPING
        if(!FParse::Param(FCommandLine::Get(),TEXT("DakotaWingPoseCheck"))) return;
        CheckHandle=FCoreDelegates::OnPostEngineInit.AddLambda([]()
        {
            const FString Report=UDakotaGliderDiagnostics::RunRuntimeWingChecks(nullptr);
            const FString Folder=FPaths::ProjectSavedDir()/TEXT("DakotaGlider");
            IFileManager::Get().MakeDirectory(*Folder,true);
            FFileHelper::SaveStringToFile(Report,*(Folder/TEXT("runtime-wing-poses.txt")));
            FPlatformMisc::RequestExit(false);
        });
#endif
    }
    virtual void ShutdownModule() override
    {
        UVectorHoverAnimInstance::UnregisterLocomotionHook();
        UWingAdaComponent::UnregisterQueueHook();
#if !UE_BUILD_SHIPPING
        if(CheckHandle.IsValid()) FCoreDelegates::OnPostEngineInit.Remove(CheckHandle);
#endif
    }
private:
#if !UE_BUILD_SHIPPING
    FDelegateHandle CheckHandle;
#endif
};
IMPLEMENT_MODULE(FWingDevelopmentModule, WingDevelopment)
