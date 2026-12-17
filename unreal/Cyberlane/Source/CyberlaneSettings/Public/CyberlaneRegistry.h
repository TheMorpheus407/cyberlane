#pragma once
#include "CoreMinimal.h"

/**
 * Self-registration without shared tables. A thing that exists once per file (a figure, a kit, an ability, a screen,
 * a world layer, a setting) registers itself where it is written:
 *
 *     CYBERLANE_REGISTER(Figure, Halo) {
 *       Registry.Add(TEXT("halo"), FCyberlaneFigureEntry{...});
 *     }
 *
 * A kind "Figure" is declared by a header named Cyberlane<Kind>Registry.h in its module's Public directory, which
 * defines the entry type and `using FCyberlane<Kind>Registry = TCyberlaneRegistry<FCyberlane<Kind>Entry>;` and
 * declares the accessor with CYBERLANE_DECLARE_REGISTRY. Build/make_registries.py scans the module for
 * CYBERLANE_REGISTER lines and writes Private/Generated/<Module>Registries.gen.cpp, which calls every registrant in
 * the order of their names and defines the accessor. Adding a file therefore changes no other file, the order is
 * the same on every machine, and nothing depends on static initialisation.
 */
template <typename TEntry>
class TCyberlaneRegistry {
public:
  void Add(FName Id, TEntry Entry) {
    checkf(!Entries.Contains(Id), TEXT("registered twice: %s"), *Id.ToString());
    Order.Add(Id);
    Entries.Add(Id, MoveTemp(Entry));
  }
  const TEntry* Find(FName Id) const { return Entries.Find(Id); }
  /** Ids in registration order (sorted by registrant name, so it is stable). */
  const TArray<FName>& Ids() const { return Order; }
  int32 Num() const { return Order.Num(); }

private:
  TArray<FName> Order;
  TMap<FName, TEntry> Entries;
};

/** In Cyberlane<Kind>Registry.h: declares `const FCyberlane<Kind>Registry& Cyberlane<Kind>Registry();`. */
#define CYBERLANE_DECLARE_REGISTRY(Api, Kind) Api const FCyberlane##Kind##Registry& Cyberlane##Kind##Registry();

/** In one .cpp file per registrant, at file scope. `Registry` is the registry to add to. */
#define CYBERLANE_REGISTER(Kind, Name) void CyberlaneRegister_##Kind##_##Name(FCyberlane##Kind##Registry& Registry)
