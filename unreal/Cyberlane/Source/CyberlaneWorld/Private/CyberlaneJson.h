#pragma once
#include "CoreMinimal.h"
#include "Components/PrimitiveComponent.h"
#include "Dom/JsonObject.h"
#include "Materials/MaterialInstanceDynamic.h"

/** Reading the scene description: numbers, arrays, colours and nested objects with defaults; material parameters. */
namespace CyberlaneJson {
inline double Num(const FJsonObject& O, const TCHAR* K, double D) { double V; return O.TryGetNumberField(K, V) ? V : D; }
inline bool Arr(const FJsonObject& O, const TCHAR* K, TArray<double>& Out) {
  const TArray<TSharedPtr<FJsonValue>>* A;
  if (!O.TryGetArrayField(K, A)) return false;
  Out.Reset();
  for (const TSharedPtr<FJsonValue>& V : *A) Out.Add(V->AsNumber());
  return true;
}
inline FLinearColor Col(const FJsonObject& O, const TCHAR* K, FLinearColor D) {
  TArray<double> A;
  return Arr(O, K, A) && A.Num() >= 3 ? FLinearColor(A[0], A[1], A[2]) : D;
}
inline const FJsonObject& Sub(const FJsonObject& O, const TCHAR* K) {
  static const FJsonObject Empty;
  const TSharedPtr<FJsonObject>* P;
  return O.TryGetObjectField(K, P) ? **P : Empty;
}
inline void ApplyParams(UPrimitiveComponent* C, const FJsonObject& Scalars, const FJsonObject& Colors) {
  if (Scalars.Values.Num() == 0 && Colors.Values.Num() == 0) return;
  for (int32 I = 0; I < C->GetNumMaterials(); ++I) {
    UMaterialInstanceDynamic* Mid = Cast<UMaterialInstanceDynamic>(C->GetMaterial(I));
    if (!Mid) Mid = C->CreateAndSetMaterialInstanceDynamic(I);
    if (!Mid) continue;
    for (const auto& KV : Scalars.Values) Mid->SetScalarParameterValue(FName(*KV.Key), KV.Value->AsNumber());
    for (const auto& KV : Colors.Values) {
      const TArray<TSharedPtr<FJsonValue>>& A = KV.Value->AsArray();
      if (A.Num() >= 3) Mid->SetVectorParameterValue(FName(*KV.Key), FLinearColor(A[0]->AsNumber(), A[1]->AsNumber(), A[2]->AsNumber(), A.Num() > 3 ? A[3]->AsNumber() : 1.0));
    }
  }
}
}
