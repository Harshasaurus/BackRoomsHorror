#pragma once

#include "CoreMinimal.h"
#include "BackroomsTypes.generated.h"

// Shared enums and data structs for the Backrooms Escape Overhaul (GDD Section 6: UBackroomsTypes.h).

UENUM(BlueprintType)
enum class EPhotoPieceID : uint8
{
	None	UMETA(DisplayName = "None"),
	Piece1	UMETA(DisplayName = "Piece 1"),
	Piece2	UMETA(DisplayName = "Piece 2"),
	Piece3	UMETA(DisplayName = "Piece 3"),
	Piece4	UMETA(DisplayName = "Piece 4")
};

UENUM(BlueprintType)
enum class ECageID : uint8
{
	None	UMETA(DisplayName = "None"),
	Cage1	UMETA(DisplayName = "Cage 1"),
	Cage2	UMETA(DisplayName = "Cage 2"),
	Cage3	UMETA(DisplayName = "Cage 3"),
	Cage4	UMETA(DisplayName = "Cage 4")
};

UENUM(BlueprintType)
enum class EHorrorEventType : uint8
{
	None						UMETA(DisplayName = "None"),
	GlobalLightFlicker			UMETA(DisplayName = "Global Light Flicker"),
	LocalizedZoneBlackout		UMETA(DisplayName = "Localized Zone Blackout"),
	PlayerSlowness				UMETA(DisplayName = "Player Slowness"),
	StaminaFreeze				UMETA(DisplayName = "Stamina Freeze (Heavy Air)"),
	SpatialAudioDecoy			UMETA(DisplayName = "Spatial Audio Decoy"),
	PhantomSilhouette			UMETA(DisplayName = "Phantom Silhouette"),
	KeypadStaticInterference	UMETA(DisplayName = "Keypad Static Interference")
};

USTRUCT(BlueprintType)
struct MYPROJECT2_API FCageConfig
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|Cage")
	ECageID CageID = ECageID::None;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|Cage")
	FText DisplayLabel;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|Cage")
	FText EnvironmentalClue;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|Cage")
	FLinearColor IndicatorColor = FLinearColor::White;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|Cage", meta = (ClampMin = "3", ClampMax = "8"))
	int32 CodeLength = 4;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|Cage")
	bool bUseEnvironmentalClue = false;
};

USTRUCT(BlueprintType)
struct MYPROJECT2_API FHintData
{
	GENERATED_BODY()

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Backrooms|Hint")
	ECageID TargetCageID = ECageID::None;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Backrooms|Hint")
	FString NumericCode;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Backrooms|Hint")
	FText CageIdentifier;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Backrooms|Hint")
	FText ClueText;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Backrooms|Hint")
	FLinearColor IndicatorColor = FLinearColor::White;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Backrooms|Hint")
	bool bUseEnvironmentalClue = false;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Backrooms|Hint")
	int32 AssignedSpawnPointIndex = INDEX_NONE;
};

USTRUCT(BlueprintType)
struct MYPROJECT2_API FCageRunAssignment
{
	GENERATED_BODY()

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Backrooms|Run")
	ECageID CageID = ECageID::None;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Backrooms|Run")
	EPhotoPieceID AssignedPiece = EPhotoPieceID::None;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Backrooms|Run")
	FString NumericCode;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Backrooms|Run")
	bool bIsUnlocked = false;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Backrooms|Run")
	bool bPieceCollected = false;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Backrooms|Run")
	bool bPiecePlaced = false;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Backrooms|Run")
	int32 AssignedHintPointIndex = INDEX_NONE;
};

USTRUCT(BlueprintType)
struct MYPROJECT2_API FMonsterTierConfig
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|Monster", meta = (ClampMin = "0", ClampMax = "4"))
	int32 Tier = 0;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|Monster", meta = (ClampMin = "0.5", ClampMax = "3.0"))
	float SpeedMultiplier = 1.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|Monster|Perception", meta = (ClampMin = "100.0"))
	float SightRadius = 3000.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|Monster|Perception", meta = (ClampMin = "100.0"))
	float LoseSightRadius = 3500.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|Monster|Perception", meta = (ClampMin = "10.0", ClampMax = "180.0"))
	float PeripheralVisionAngleDegrees = 85.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|Monster|Perception", meta = (ClampMin = "0.0"))
	float HearingRange = 900.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|Monster|Perception", meta = (ClampMin = "0.5"))
	float SuspicionGainMultiplier = 1.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|Monster|Patrol")
	bool bIncludeHubInPatrol = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|Monster|Lunge")
	bool bEnableLOSLunge = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|Monster|Lunge", meta = (ClampMin = "1.0"))
	float LungeSpeedMultiplier = 1.35f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|Monster|Lunge", meta = (ClampMin = "0.1"))
	float LungeDuration = 1.5f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|Monster|Lunge", meta = (ClampMin = "1.0"))
	float LungeCooldown = 10.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|Monster|Environment", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float HallwayLightKillFraction = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|Monster|Endgame")
	bool bEnableSoftZonePing = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|Monster|Endgame", meta = (ClampMin = "1.0"))
	float SoftPingIntervalMin = 15.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|Monster|Endgame", meta = (ClampMin = "1.0"))
	float SoftPingIntervalMax = 20.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|Monster|Endgame", meta = (ClampMin = "100.0"))
	float SoftPingMinRadius = 600.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|Monster|Endgame", meta = (ClampMin = "100.0"))
	float SoftPingMaxRadius = 900.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|Monster|Environment")
	bool bEnableRedEmergencyLighting = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|Monster|Audio", meta = (ClampMin = "0.0"))
	float AmbientHumVolumeMultiplier = 1.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|Monster|Audio", meta = (ClampMin = "0.1"))
	float MonsterVocalPitchMultiplier = 1.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|Monster|Audio", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float MetaSoundDistortionParam = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|Monster|Director", meta = (ClampMin = "0.25", ClampMax = "2.0"))
	float EventIntervalMultiplier = 1.0f;
};

USTRUCT(BlueprintType)
struct MYPROJECT2_API FHorrorEventWeight
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|Horror")
	EHorrorEventType EventType = EHorrorEventType::None;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|Horror", meta = (ClampMin = "0.0"))
	float Weight = 1.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|Horror", meta = (ClampMin = "0.0"))
	float CooldownSeconds = 20.0f;

	// True for movement-impairing debuffs gated by MinSafeDebuffDistance.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Backrooms|Horror")
	bool bIsDebuff = false;
};
