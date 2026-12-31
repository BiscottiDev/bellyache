#include "Anim/TipClips.h"

#include "HAL/FileManager.h"
#include "HAL/PlatformTime.h"
#include "Misc/FileHelper.h"
#include "Tip.h"
#include "View/TipAssets.h"

namespace
{
#define TIP_N(Id, Name, Rest) TEXT(Name),
#define TIP_R(Id, Name, Rest) (float)(Rest),
	const TCHAR* const BodyNames[] = { TIP_BODY(TIP_N) };
	const float BodyRest[] = { TIP_BODY(TIP_R) };
	const TCHAR* const HandNames[] = { TIP_HAND(TIP_N) };
	const float HandRest[] = { TIP_HAND(TIP_R) };
#undef TIP_N
#undef TIP_R

	float EaseOf(ETipEase E, float U)
	{
		switch (E)
		{
		case ETipEase::In: return U * U * (0.4f + 0.6f * U);
		case ETipEase::Out: { const float K = 1.f - U; return 1.f - K * K * (0.4f + 0.6f * K); }
		case ETipEase::Back: { const float K = U - 1.f; return 1.f + K * K * (2.7f * K + 1.7f); }
		case ETipEase::Line: return U;
		case ETipEase::Jump: return U < 1.f ? 0.f : 1.f;
		default: return U * U * (3.f - 2.f * U);
		}
	}

	/** One name in the file can mean several numbers */
	void Expand(const FTipRig& Rig, const FString& Name, TArray<int32, TInlineAllocator<2>>& Out)
	{
		if (const int32 i = Rig.Find(Name); i >= 0) { Out.Add(i); return; }
		FString A, B;
		if (Name == TEXT("lid") || Name == TEXT("low") || Name == TEXT("tilt")) { A = Name + TEXT(".l"); B = Name + TEXT(".r"); }
		else if (Name.Len() > 2 && Name[1] == TEXT('.')) { A = Name.Left(1) + TEXT("l") + Name.Mid(1); B = Name.Left(1) + TEXT("r") + Name.Mid(1); }
		const int32 L = Rig.Find(A), R = Rig.Find(B);
		if (L >= 0) Out.Add(L);
		if (R >= 0) Out.Add(R);
	}
}

const FTipRig& FTipRig::Body() { static const FTipRig R{ TipPose::BodyCount, BodyNames, BodyRest }; return R; }
const FTipRig& FTipRig::Hands() { static const FTipRig R{ TipPose::HandCount, HandNames, HandRest }; return R; }

int32 FTipRig::Find(const FString& Name) const
{
	for (int32 i = 0; i < Count; ++i) if (Name == Names[i]) return i;
	return INDEX_NONE;
}

float FTipClip::Sample(const FTrack& Track, float T) const
{
	const TArray<FKey>& K = Track.Keys;
	if (T <= K[0].T) return K[0].V;
	for (int32 i = 1; i < K.Num(); ++i)
		if (T < K[i].T)
		{
			const float U = (T - K[i - 1].T) / FMath::Max(1e-4f, K[i].T - K[i - 1].T);
			return FMath::Lerp(K[i - 1].V, K[i].V, EaseOf(K[i].Ease, U));
		}
	return K.Last().V;
}

FTipClips& FTipClips::Get() { static FTipClips C; return C; }

const FTipClip* FTipClips::Find(FName Name)
{
	Refresh();
	const TSharedPtr<FTipClip>* C = Clips.Find(Name);
	return C ? C->Get() : nullptr;
}

TArray<FName> FTipClips::List() const { TArray<FName> K; Clips.GetKeys(K); return K; }

void FTipClips::Refresh(bool bForce)
{
	const double Now = FPlatformTime::Seconds();
	if (!bForce && Now < NextLook) return;
	NextLook = Now + (UE_BUILD_SHIPPING ? 1e9 : 0.5);
	const FDateTime Stamp = IFileManager::Get().GetTimeStamp(*TipAssets::File(TEXT("Data/clips.txt")));
	if (Generation > 0 && Stamp == Read) return;
	Read = Stamp;
	Load();
	++Generation;
}

void FTipClips::Load()
{
	TArray<FString> Lines;
	if (!FFileHelper::LoadFileToStringArray(Lines, *TipAssets::File(TEXT("Data/clips.txt")))) { UE_LOG(LogTip, Error, TEXT("CLIPS cannot read Data/clips.txt")); return; }
	Clips.Reset();
	TMap<FString, TArray<FString>> Poses;
	TSharedPtr<FTipClip> C;
	const FTipRig* Rig = &FTipRig::Body();
	FString PoseName;
	for (int32 n = 0; n < Lines.Num(); ++n)
	{
		FString L = Lines[n];
		int32 Hash;
		if (L.FindChar(TEXT(';'), Hash)) L.LeftInline(Hash);
		TArray<FString> W;
		L.ParseIntoArrayWS(W);
		if (!W.Num()) continue;
		if (W[0] == TEXT("pose") && W.Num() > 1) { PoseName = W[1]; TArray<FString>& P = Poses.Add(PoseName); for (int32 i = 2; i < W.Num(); ++i) P.Add(W[i]); C.Reset(); continue; }
		if (W[0] == TEXT("clip") && W.Num() > 2)
		{
			C = MakeShared<FTipClip>();
			PoseName.Reset();
			C->Name = FName(*W[1]);
			C->Length = FCString::Atof(*W[2]);
			Rig = &FTipRig::Body();
			for (int32 i = 3; i < W.Num(); ++i)
			{
				FString K, V;
				if (W[i] == TEXT("loop")) C->bLoop = true;
				else if (W[i].Split(TEXT("="), &K, &V))
				{
					if (K == TEXT("layer")) C->Layer = FName(*V);
					else if (K == TEXT("in")) C->In = FCString::Atof(*V);
					else if (K == TEXT("out")) C->Out = FCString::Atof(*V);
					else if (K == TEXT("rig")) Rig = V == TEXT("hands") ? &FTipRig::Hands() : &FTipRig::Body();
				}
			}
			Clips.Add(C->Name, C);
			continue;
		}
		if (!PoseName.IsEmpty()) { Poses[PoseName].Append(W); continue; }
		if (!C) { UE_LOG(LogTip, Error, TEXT("CLIPS line %d belongs to nothing"), n + 1); continue; }
		const float T = FCString::Atof(*W[0]);
		W.RemoveAt(0);
		// a pose stands for its numbers
		TArray<FString> X;
		for (const FString& S : W)
		{
			if (S[0] != TEXT('@')) { X.Add(S); continue; }
			if (const TArray<FString>* P = Poses.Find(S.Mid(1))) X.Append(*P);
			else UE_LOG(LogTip, Error, TEXT("CLIPS line %d: no pose %s"), n + 1, *S);
		}
		for (int32 i = 0; i < X.Num(); ++i)
		{
			FString Name = X[i];
			if (Name[0] == TEXT('!')) { C->Cues.Add({ T, FName(*Name.Mid(1)) }); continue; }
			ETipEase E = ETipEase::Glide;
			bool bAdd = false;
			for (bool bMore = true; bMore && Name.Len() > 1;)
			{
				switch (Name[0])
				{
				case TEXT('+'): bAdd = true; break;
				case TEXT('~'): E = ETipEase::Glide; break;
				case TEXT('>'): E = ETipEase::In; break;
				case TEXT('<'): E = ETipEase::Out; break;
				case TEXT('^'): E = ETipEase::Back; break;
				case TEXT('='): E = ETipEase::Line; break;
				case TEXT('#'): E = ETipEase::Jump; break;
				default: bMore = false; continue;
				}
				Name.RightChopInline(1);
			}
			if (i + 1 >= X.Num()) { UE_LOG(LogTip, Error, TEXT("CLIPS line %d: %s has no value"), n + 1, *Name); break; }
			const bool bSame = X[++i] == TEXT(".");
			const float V = FCString::Atof(*X[i]);
			TArray<int32, TInlineAllocator<2>> Ids;
			Expand(*Rig, Name, Ids);
			if (!Ids.Num()) UE_LOG(LogTip, Error, TEXT("CLIPS line %d: no number called %s"), n + 1, *Name);
			for (const int32 Id : Ids)
			{
				FTipClip::FTrack* Tr = C->Tracks.FindByPredicate([Id, bAdd](const FTipClip::FTrack& Q) { return Q.Id == Id && Q.bAdd == bAdd; });
				if (!Tr) { Tr = &C->Tracks.AddDefaulted_GetRef(); Tr->Id = Id; Tr->bAdd = bAdd; }
				if (bSame && !Tr->Keys.Num()) UE_LOG(LogTip, Error, TEXT("CLIPS line %d: %s has nothing to stay at"), n + 1, *Name);
				Tr->Keys.Add({ T, bSame && Tr->Keys.Num() ? Tr->Keys.Last().V : V, E });
			}
		}
	}
	for (auto& K : Clips)
	{
		for (FTipClip::FTrack& T : K.Value->Tracks) T.Keys.StableSort([](const FTipClip::FKey& A, const FTipClip::FKey& B) { return A.T < B.T; });
		K.Value->Cues.StableSort([](const FTipClip::FCue& A, const FTipClip::FCue& B) { return A.T < B.T; });
		for (FTipClip::FTrack& T : K.Value->Tracks)
			for (const FTipClip::FTrack& O : K.Value->Tracks) for (const FTipClip::FKey& Q : O.Keys) if (Q.T < T.Keys[0].T) T.From = FMath::Max(T.From, Q.T);
	}
	UE_LOG(LogTip, Display, TEXT("CLIPS %d motions read"), Clips.Num());
}

void FTipPlayer::Play(FName Clip, float Speed, float Hold, bool bRestart)
{
	const FTipClip* C = FTipClips::Get().Find(Clip);
	if (!C) { UE_LOG(LogTip, Warning, TEXT("no motion called %s"), *Clip.ToString()); return; }
	for (FTrack& T : Now)
	{
		if (T.bLeaving) continue;
		if (T.Clip == Clip && !bRestart) { T.Hold = Hold; T.Speed = Speed; return; }
		const FTipClip* O = FTipClips::Get().Find(T.Clip);
		if (T.Clip == Clip || (O && O->Layer == C->Layer && C->Layer != FName("add"))) T.bLeaving = true;
	}
	FTrack& N = Now.AddDefaulted_GetRef();
	N.Clip = Clip;
	N.Speed = Speed;
	N.Hold = Hold;
}

void FTipPlayer::Stop(FName Clip) { for (FTrack& T : Now) if (T.Clip == Clip) T.bLeaving = true; }
void FTipPlayer::StopAll() { for (FTrack& T : Now) T.bLeaving = true; }
void FTipPlayer::StopLayer(FName Layer) { for (FTrack& T : Now) if (const FTipClip* C = FTipClips::Get().Find(T.Clip); C && C->Layer == Layer) T.bLeaving = true; }
bool FTipPlayer::IsPlaying(FName Clip) const { return Now.ContainsByPredicate([Clip](const FTrack& T) { return T.Clip == Clip && !T.bLeaving; }); }

float FTipPlayer::LayerWeight(FName Layer) const
{
	float W = 0.f;
	for (const FTrack& T : Now) if (const FTipClip* C = FTipClips::Get().Find(T.Clip); C && C->Layer == Layer) W = FMath::Max(W, T.Weight);
	return W;
}

float FTipPlayer::Wish(int32 Id, float Else) const
{
	for (int32 n = Now.Num() - 1; n >= 0; --n)
	{
		const FTrack& T = Now[n];
		const FTipClip* C = T.bLeaving ? nullptr : FTipClips::Get().Find(T.Clip);
		if (!C) continue;
		for (const FTipClip::FTrack& Tr : C->Tracks) if (Tr.Id == Id && !Tr.bAdd) return C->Sample(Tr, C->bLoop && C->Length > 0.f ? FMath::Fmod(T.T, C->Length) : T.T);
	}
	return Else;
}

void FTipPlayer::Step(float Dt, FTipPose& Pose, TFunctionRef<void(FName)> Cue)
{
	auto Soft = [](float W) { return W * W * (3.f - 2.f * W); };
	// how far each one is on its way in or out
	for (FTrack& T : Now)
	{
		const FTipClip* C = FTipClips::Get().Find(T.Clip);
		if (!C) continue;
		T.T += Dt * T.Speed;
		if (T.Hold >= 0.f) { T.Hold -= Dt; if (T.Hold <= 0.f) T.bLeaving = true; T.Hold = FMath::Max(T.Hold, 0.f); }
		if (!C->bLoop && T.T >= C->Length - C->Out * T.Speed) T.bLeaving = true;
		if (!T.bLeaving) T.Weight = FMath::Min(T.Weight + Dt / FMath::Max(1e-3f, C->In), 1.f);
	}
	for (int32 n = 0; n < Now.Num(); ++n)
	{
		FTrack& T = Now[n];
		const FTipClip* C = FTipClips::Get().Find(T.Clip);
		if (!C) { Now.RemoveAt(n--); continue; }
		// one that is replaced stays below the new one until that has come in completely: the pose goes from one straight to the other and not
		// by way of doing nothing
		const FTipClip* Next = nullptr;
		float In = 0.f;
		for (int32 m = n + 1; T.bLeaving && m < Now.Num(); ++m)
		{
			const FTipClip* O = Now[m].bLeaving ? nullptr : FTipClips::Get().Find(Now[m].Clip);
			if (O && (C->Layer == FName("add") ? Now[m].Clip == T.Clip : O->Layer == C->Layer)) { Next = O; In = Now[m].Weight; }
		}
		if (T.bLeaving && !Next) T.Weight = FMath::Max(T.Weight - Dt / FMath::Max(1e-3f, C->Out), 0.f);
		if (T.bLeaving && (Next ? In >= 1.f : T.Weight <= 0.f)) { Now.RemoveAt(n--); continue; }

		float At = T.T;
		if (C->bLoop && C->Length > 0.f) { At = FMath::Fmod(T.T, C->Length); if (At < FMath::Fmod(FMath::Max(T.T - Dt * T.Speed, 0.f), C->Length)) T.Cue = 0; }
		for (; T.Cue < C->Cues.Num() && C->Cues[T.Cue].T <= At; ++T.Cue) if (!T.bLeaving || (!Next && T.Weight > 0.5f)) Cue(C->Cues[T.Cue].What);
		const float K = Soft(T.Weight), Rest = 1.f - Soft(In);
		for (const FTipClip::FTrack& Tr : C->Tracks)
		{
			const float V = C->Sample(Tr, At);
			const bool bTaken = Next && !Tr.bAdd && Next->Tracks.ContainsByPredicate([&](const FTipClip::FTrack& X) { return X.Id == Tr.Id && !X.bAdd; });
			float W = bTaken ? K : K * Rest;
			if (const float First = Tr.Keys[0].T; First > 0.f && !C->bLoop && At < First) W *= Soft(FMath::Clamp((At - Tr.From) / FMath::Max(First - Tr.From, 1e-3f), 0.f, 1.f));
			if (Tr.bAdd) Pose.V[Tr.Id] += V * W; else Pose.V[Tr.Id] = FMath::Lerp(Pose.V[Tr.Id], V, W);
		}
	}
}
