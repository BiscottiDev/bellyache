// Hand-made motions, written as key poses in Data/clips.txt. The file is read again whenever it changes, so a motion can be
// polished while the game runs.
//
//   clip <name> <seconds> [loop] [layer=body|upper|face|add] [in=0.1] [out=0.2] [rig=hands]
//     <time> <name> <value> <name> <value> ...
//
// Every number has its own track: it moves only between the lines that mention it. A track replaces what the body does by itself; with a +
// in front of the name it is added. "w.lift" means both wings, "f.z" both feet, "lid", "low", "tilt" both eyes, "h.x" both hands.
// The way to a key: ~name glides in and out (normal), >name starts slowly, <name arrives slowly, ^name shoots past it and comes back,
// =name goes straight, #name jumps. A dot in place of the value means: still what it was. "@name" as the only word of a key line copies the numbers of "pose <name>".
#pragma once

#include "Anim/TipPose.h"
#include "CoreMinimal.h"

enum class ETipEase : uint8 { Glide, In, Out, Back, Line, Jump };

struct FTipClip
{
	struct FKey { float T, V; ETipEase Ease; };
	/** From: a number that is first mentioned later on comes in between the line before and that one, and is left alone until then */
	struct FTrack { int32 Id; bool bAdd; TArray<FKey> Keys; float From = 0.f; };
	FName Name;
	float Length = 1.f, In = 0.10f, Out = 0.20f;
	bool bLoop = false;
	FName Layer = "body";
	TArray<FTrack> Tracks;
	/** Moments that make a sound or something else: "0.4 !slap" */
	struct FCue { float T; FName What; };
	TArray<FCue> Cues;
	float Sample(const FTrack& Track, float T) const;
};

class FTipClips
{
public:
	static FTipClips& Get();
	const FTipClip* Find(FName Name);
	/** Looks at the file's date now and then */
	void Refresh(bool bForce = false);
	int32 Generation = 0;
	TArray<FName> List() const;
private:
	TMap<FName, TSharedPtr<FTipClip>> Clips;
	FDateTime Read;
	double NextLook = 0.0;
	void Load();
};

/** Plays clips on top of a pose, one per layer, old ones fade out while new ones fade in */
struct FTipPlayer
{
	struct FTrack
	{
		FName Clip;
		float T = 0.f, Speed = 1.f, Weight = 0.f, Hold = -1.f;
		bool bLeaving = false;
		int32 Cue = 0;
	};
	TArray<FTrack> Now;
	/** Hold: how long a looping clip goes on, below zero until Stop */
	void Play(FName Clip, float Speed = 1.f, float Hold = -1.f, bool bRestart = true);
	void Stop(FName Clip);
	void StopLayer(FName Layer);
	void StopAll();
	bool IsPlaying(FName Clip) const;
	/** How much a layer is in charge, 0 to 1 */
	float LayerWeight(FName Layer) const;
	/** What the newest clip that knows this number wants it to be, not mixed with anything */
	float Wish(int32 Id, float Else) const;
	void Step(float Dt, FTipPose& Pose, TFunctionRef<void(FName)> Cue);
};
