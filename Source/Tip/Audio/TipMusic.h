// Music. OGG files straight out of Data/music, taken apart while they play: one piece at a time, round and round without a seam,
// perhaps with a jingle in front. What there is and how loud it is says Data/music.txt.
#pragma once

#include "CoreMinimal.h"
#include "Components/SynthComponent.h"
#include "TipMusic.generated.h"

class FTipMusicBox;

UCLASS()
class TIP_API UTipMusic : public USynthComponent
{
	GENERATED_BODY()
public:
	UTipMusic(const FObjectInitializer& I);

	struct FPiece { float Gain = 1.f, Beat = 120.f; FString Title; };
	const FPiece* Find(FName Name) const { return All.Find(Name); }
	/** What will be needed soon: it is read now. Everything else is forgotten */
	void Fetch(const TArray<FName>& Names);
	/** Every frame: what should play. None: silence. First: a jingle, played before the piece begins. Fade: seconds in which the one before goes away */
	void Want(FName Name, FName First, float Fade);
	/** Every frame. Level 0..1; Dull 0..1: as if behind a wall; Thin 0..1: only the upper half of it is left */
	void Mix(float Level, float Dull, float Thin);

	FName Now() const { return Asked; }
	/** Seconds since the piece was asked for */
	float Since() const { return (float)(FPlatformTime::Seconds() - AskedAt); }
	/** How many beats of it are over; the jingle and silence have none: -1 */
	double Beats() const;
	/** Beats per second */
	double Tempo() const;

protected:
	virtual bool Init(int32& SampleRate) override;
	virtual ISoundGeneratorPtr CreateSoundGenerator(const FSoundGeneratorInitParams& P) override;

private:
	TMap<FName, FPiece> All;
	FName Asked;
	double AskedAt = 0.0;
	TSharedPtr<FTipMusicBox, ESPMode::ThreadSafe> Player;
};
