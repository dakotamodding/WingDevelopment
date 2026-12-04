#pragma once
#include "CoreMinimal.h"

namespace WingAda
{
    inline constexpr uint8 NoWarning=255;
    inline constexpr const TCHAR* Names[]={
        TEXT("WingDevelopment_ADA_BoostFuelDepleted"),TEXT("WingDevelopment_ADA_HoverFuelDepleted"),
        TEXT("WingDevelopment_ADA_FirstOneMinuteFlight"),TEXT("WingDevelopment_ADA_FirstTwoMinuteFlight"),
        TEXT("WingDevelopment_ADA_FirstThreeMinuteFlight"),TEXT("WingDevelopment_ADA_FirstFourMinuteFlight"),
        TEXT("WingDevelopment_ADA_FirstFiveMinuteFlight"),
        TEXT("WingDevelopment_ADA_FlightTheoryI"),TEXT("WingDevelopment_ADA_FlightWingsUnlocked"),
        TEXT("WingDevelopment_ADA_FlightTheoryII"),TEXT("WingDevelopment_ADA_MechanicalWingsUnlocked"),
        TEXT("WingDevelopment_ADA_FlightTheoryIII"),TEXT("WingDevelopment_ADA_PoweredWingsUnlocked"),
        TEXT("WingDevelopment_ADA_VectorWingsUnlocked"),
        TEXT("WingDevelopment_ADA_HighAltitude"),TEXT("WingDevelopment_ADA_UnsafeAltitudeWarning"),
        TEXT("WingDevelopment_ADA_HighSpeed")};

    inline constexpr uint8 FirstFlightComment=14;
    inline constexpr const TCHAR* FlightChatKeys[]={TEXT("altitude"),TEXT("ceiling"),TEXT("speed")};

    // RPC actions 7/8 remain stop/status; research replays use actions 9..15.
    inline constexpr const TCHAR* ResearchChatKeys[]={
        TEXT("theory1"),TEXT("flight"),TEXT("theory2"),TEXT("mechanical"),
        TEXT("theory3"),TEXT("powered"),TEXT("vector")};
    inline int32 DebugMessageIndex(uint8 Action)
    {
        return Action<7?Action:Action>=9 && Action<=18?Action-2:INDEX_NONE;
    }

    // Heights are world Z in metres, not clearance above terrain. The stock map
    // damage ceiling is approximately Z=2000m; validate the lead in the live map.
    inline bool UnsafeAltitude(float Z,float Up)
    {
        return Z>=1800.f || (Up>0.f && Z+Up*6.f>=2000.f);
    }
    inline uint8 FlightCommentContext(bool WingFlight,float Z,float Speed,float Up)
    {
        if(!WingFlight) return 0;
        return (Z>=1000.f?1:0) | (UnsafeAltitude(Z,Up)?2:0) | (Speed>=100.f?4:0);
    }
    struct FFlightComments
    {
        float AltitudeSeconds=0.f;
        float SpeedSeconds=0.f;
        uint8 Latched=0;
        double NextAllowed[3]={0.,0.,0.};
        void ResetEpisode(){AltitudeSeconds=SpeedSeconds=0.f;Latched=0;}
        uint8 Advance(bool WingFlight,float Z,float Speed,float Up,float Dt,double Now)
        {
            if(!WingFlight){ResetEpisode();return 0;}
            const uint8 Context=FlightCommentContext(true,Z,Speed,Up);
            AltitudeSeconds=(Context&1)?AltitudeSeconds+FMath::Max(Dt,0.f):0.f;
            SpeedSeconds=(Context&4)?SpeedSeconds+FMath::Max(Dt,0.f):0.f;
            if(Z<900.f) Latched&=~1;
            if(Z<1600.f && !(Context&2)) Latched&=~2;
            uint8 Ready=((Context&1) && AltitudeSeconds>=3.f?1:0) | (Context&2)
                | ((Context&4) && SpeedSeconds>=5.f?4:0);
            // Safety takes precedence over the two observational comments.
            if(Context&2) Ready&=2;
            uint8 New=0;
            for(uint8 I=0;I<3;++I)
                if((Ready&(1<<I)) && !(Latched&(1<<I)) && Now>=NextAllowed[I])
                {
                    New|=1<<I;Latched|=1<<I;
                    NextAllowed[I]=Now+(I==1?60.:600.);
                }
            return New;
        }
    };

    struct FContinuousFlight
    {
        double Seconds=0.0;
        uint8 Crossed=0;
        void Reset(){Seconds=0.0;Crossed=0;}
        uint8 Advance(bool WingFlight,float Dt)
        {
            if(!WingFlight){Reset();return 0;}
            Seconds+=FMath::Max(Dt,0.f);
            uint8 New=0;
            for(uint8 Minute=0;Minute<5;++Minute)
                if(Seconds>=60.0*(Minute+1) && !(Crossed&(1<<Minute))) New|=1<<Minute;
            Crossed|=New;
            return New;
        }
    };

    inline uint8 Depletion(bool HadFuel,bool HasFuel,bool BurnedFuel,bool Hover,bool Grid)
    {
        if(!HadFuel || HasFuel || !BurnedFuel) return NoWarning;
        return Hover?(Grid?NoWarning:1):0;
    }

    inline bool WarningApplies(uint8 Kind,bool Flying,bool Hover,bool HasFuel,bool Grid)
    {
        return Flying && !HasFuel && (Kind==0?!Hover:Kind==1 && Hover && !Grid);
    }
}
