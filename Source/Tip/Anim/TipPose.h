// A pose is a list of numbers with names. The same machinery moves whole penguins and the flippers in first person.
//
// Angles in degrees, lengths in centimetres.
//   .p  leans forward / nods down     .y  turns right     .r  leans to the right
// Wings: lift 0 hangs down, 90 straight out, 170 up; swing forward and back when hanging; sweep forward and back when spread;
//        twist about its own length; elbow, wrist, tip curl towards the inner side.
#pragma once

#include "CoreMinimal.h"

namespace TipPose
{
	// index, name in the clip file, value when nothing happens
#define TIP_BODY(X) \
	X(RootX, "root.x", 0) X(RootY, "root.s", 0) X(RootZ, "root.z", 0) X(RootP, "root.p", 0) X(RootYaw, "root.y", 0) X(RootR, "root.r", 0) \
	X(HipP, "hip.p", 0) X(HipY, "hip.y", 0) X(HipR, "hip.r", 0) \
	X(SpineP, "spine.p", 0) X(SpineY, "spine.y", 0) X(SpineR, "spine.r", 0) \
	X(NeckP, "neck.p", 0) X(NeckY, "neck.y", 0) X(NeckR, "neck.r", 0) X(NeckL, "neck.long", 0) \
	X(HeadP, "head.p", 0) X(HeadY, "head.y", 0) X(HeadR, "head.r", 0) \
	X(Jaw, "jaw", 0) X(Squash, "squash", 0) X(Belly, "belly", 0) \
	X(EyeY, "eye.y", 0) X(EyeP, "eye.p", 0) X(LidL, "lid.l", 0.84f) X(LidR, "lid.r", 0.84f) X(LowL, "low.l", 0.10f) X(LowR, "low.r", 0.10f) X(TiltL, "tilt.l", 0) X(TiltR, "tilt.r", 0) X(Pupil, "pupil", 0.5f) \
	X(WL_Lift, "wl.lift", 14) X(WL_Swing, "wl.swing", 0) X(WL_Sweep, "wl.sweep", 0) X(WL_Twist, "wl.twist", 0) X(WL_Elbow, "wl.elbow", 0) X(WL_Wrist, "wl.wrist", 0) X(WL_Tip, "wl.tip", 0) \
	X(WR_Lift, "wr.lift", 14) X(WR_Swing, "wr.swing", 0) X(WR_Sweep, "wr.sweep", 0) X(WR_Twist, "wr.twist", 0) X(WR_Elbow, "wr.elbow", 0) X(WR_Wrist, "wr.wrist", 0) X(WR_Tip, "wr.tip", 0) \
	X(FL_X, "fl.x", 0) X(FL_Y, "fl.s", 0) X(FL_Z, "fl.z", 0) X(FL_P, "fl.p", 0) X(FL_Yaw, "fl.y", 0) X(FL_Toes, "fl.toes", 0) \
	X(FR_X, "fr.x", 0) X(FR_Y, "fr.s", 0) X(FR_Z, "fr.z", 0) X(FR_P, "fr.p", 0) X(FR_Yaw, "fr.y", 0) X(FR_Toes, "fr.toes", 0) \
	X(TailP, "tail.p", 0) X(TailY, "tail.y", 0) X(HatZ, "hat.z", 0) X(HatP, "hat.p", 0) X(HatR, "hat.r", 0) \
	X(Plant, "plant", 1) X(LookK, "look", 1) X(Prop, "prop", 0) X(Stow, "stow", 0)

	enum EBody : int32
	{
#define TIP_E(Id, Name, Rest) Id,
		TIP_BODY(TIP_E)
		BodyCount
	};

	// first person, in front of the camera: x away, s outwards from the middle, z up. A flipper is placed by its wrist; r 0 has the palm
	// down, 90 the thumb up; y + turns outwards. grip 1: it goes wherever the tool goes. bend shifts the elbow outwards
#define TIP_HAND(X) \
	X(HL_X, "hl.x", 0) X(HL_Y, "hl.s", 0) X(HL_Z, "hl.z", 0) X(HL_P, "hl.p", 0) X(HL_Yaw, "hl.y", 0) X(HL_R, "hl.r", 0) X(HL_Bend, "hl.bend", 0) X(HL_Curl, "hl.curl", 0) X(HL_Spread, "hl.spread", 0) X(HL_Thumb, "hl.thumb", 0) X(HL_On, "hl.on", 0) X(HL_Grip, "hl.grip", 0) \
	X(HR_X, "hr.x", 0) X(HR_Y, "hr.s", 0) X(HR_Z, "hr.z", 0) X(HR_P, "hr.p", 0) X(HR_Yaw, "hr.y", 0) X(HR_R, "hr.r", 0) X(HR_Bend, "hr.bend", 0) X(HR_Curl, "hr.curl", 0) X(HR_Spread, "hr.spread", 0) X(HR_Thumb, "hr.thumb", 0) X(HR_On, "hr.on", 0) X(HR_Grip, "hr.grip", 0) \
	X(T_X, "tool.x", 0) X(T_Y, "tool.s", 0) X(T_Z, "tool.z", 0) X(T_P, "tool.p", 0) X(T_Yaw, "tool.y", 0) X(T_R, "tool.r", 0) X(T_Part, "tool.part", 0) \
	X(C_X, "cam.x", 0) X(C_Y, "cam.s", 0) X(C_Z, "cam.z", 0) X(C_P, "cam.p", 0) X(C_Yaw, "cam.y", 0) X(C_R, "cam.r", 0) X(C_Fov, "cam.fov", 0) \
	X(P_X, "prop.x", 0) X(P_Y, "prop.s", 0) X(P_Z, "prop.z", 0) X(P_P, "prop.p", 0) X(P_Yaw, "prop.y", 0) X(P_R, "prop.r", 0) X(P_On, "prop.on", 0) X(P_Is, "prop", 0)

	enum EHand : int32
	{
		TIP_HAND(TIP_E)
		HandCount
#undef TIP_E
	};

	constexpr int32 MaxCount = 96;
	static_assert((int32)BodyCount <= (int32)MaxCount && (int32)HandCount <= (int32)MaxCount);
	/** How far the numbers of the right wing or foot lie behind the ones of the left */
	constexpr int32 WingStride = WR_Lift - WL_Lift, FootStride = FR_X - FL_X, HandStride = HR_X - HL_X;
}

/** Names and resting values of one kind of pose */
struct FTipRig
{
	int32 Count = 0;
	const TCHAR* const* Names = nullptr;
	const float* Rest = nullptr;
	static const FTipRig& Body();
	static const FTipRig& Hands();
	int32 Find(const FString& Name) const;
};

struct FTipPose
{
	float V[TipPose::MaxCount];

	FTipPose() { FMemory::Memzero(V); }
	explicit FTipPose(const FTipRig& R) { FMemory::Memzero(V); FMemory::Memcpy(V, R.Rest, R.Count * sizeof(float)); }
	float& operator[](int32 i) { return V[i]; }
	float operator[](int32 i) const { return V[i]; }

	/** Moves everything towards another pose */
	void Blend(const FTipPose& To, float K) { if (K > 0.f) for (int32 i = 0; i < TipPose::MaxCount; ++i) V[i] += (To.V[i] - V[i]) * K; }
	void To(int32 i, float Value, float K) { V[i] += (Value - V[i]) * K; }
	/** Both wings, or both feet, at once: i is the number of the left one */
	void Wings(int32 i, float Value, float K = 1.f) { To(i, Value, K); To(i + TipPose::WingStride, Value, K); }
	void Feet(int32 i, float Value, float K = 1.f) { To(i, Value, K); To(i + TipPose::FootStride, Value, K); }
	void Lids(float Upper, float Lower, float Tilt, float K = 1.f)
	{
		using namespace TipPose;
		To(LidL, Upper, K); To(LidR, Upper, K); To(LowL, Lower, K); To(LowR, Lower, K); To(TiltL, Tilt, K); To(TiltR, Tilt, K);
	}
};
