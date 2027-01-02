// The lookup for the widgets' own texts (Public/CyberlaneWords.h): the client's words, or plain English without them
// (a still, a test).
#include "CyberlaneWords.h"

#include "UiText.h"

namespace CyberlaneWordsState {
/** The words in use, and how often they were exchanged: with their own revision it says whether texts are still right. */
static std::shared_ptr<const cl::view::Words> Now;
static uint32 Exchanges = 0;

#if CYBERLANE_NATIVE_CLIENT
/** Without words the English goes the same way, so that a pattern is filled by the same rules. */
static std::shared_ptr<const cl::view::Words> MakeEnglish() {
  return cl::view::Words::create({});
}
#else
/** The words of a build without native/ (CyberlaneNative.Build.cs): English, its places filled one after the other. */
class FEnglish final : public cl::view::Words {
public:
  virtual const std::vector<cl::view::Language>& languages() const override { return None; }
  virtual const std::string& active() const override { return Code; }
  virtual const std::string& chosen() const override { return Code; }
  virtual void restore(std::string_view) override {}
  virtual void choose(std::string_view) override {}
  virtual std::uint32_t revision() const override { return 0; }
  virtual std::string say(std::string_view English) const override { return std::string(English); }
  virtual std::string sayIn(std::string_view, std::string_view English) const override { return std::string(English); }
  virtual std::string format(std::string_view Pattern, const cl::view::WordArgs& Args) const override {
    std::string Out(Pattern);
    for (const auto& [Name, Value] : Args) {
      const std::string Place = "{" + std::string(Name) + "}";
      if (const std::size_t At = Out.find(Place); At != std::string::npos) Out.replace(At, Place.size(), Value);
    }
    return Out;
  }
  virtual std::string count(double N, int Decimals, std::string_view One, std::string_view Other, const cl::view::WordArgs& Args) const override {
    cl::view::WordArgs All = Args;
    All.emplace_back("n", number(N, Decimals));
    return format(N == 1.0 && Decimals <= 0 ? One : Other, All);
  }
  virtual std::string number(double Value, int Decimals) const override { return TCHAR_TO_UTF8(*FString::Printf(TEXT("%.*f"), Decimals, Value)); }
  virtual const std::vector<std::pair<std::string, std::string>>& capitals() const override { return NoPairs; }

private:
  std::vector<cl::view::Language> None;
  std::vector<std::pair<std::string, std::string>> NoPairs;
  std::string Code = "en";
};
static std::shared_ptr<const cl::view::Words> MakeEnglish() {
  return std::make_shared<FEnglish>();
}
#endif

static const cl::view::Words& Get() {
  if (Now) return *Now;
  static const std::shared_ptr<const cl::view::Words> English = MakeEnglish();
  return *English;
}
}  // namespace CyberlaneWordsState

void CyberlaneWords::Use(std::shared_ptr<const cl::view::Words> Words) {
  CyberlaneWordsState::Now = MoveTemp(Words);
  ++CyberlaneWordsState::Exchanges;
}

uint32 CyberlaneWords::Revision() {
  return HashCombineFast(CyberlaneWordsState::Exchanges, CyberlaneWordsState::Get().revision());
}

FText CyberlaneWords::Say(const char* English) {
  return CyberlaneUiText::Text(CyberlaneWordsState::Get().say(English));
}

FText CyberlaneWords::SayIn(const char* Context, const char* English) {
  return CyberlaneUiText::Text(CyberlaneWordsState::Get().sayIn(Context, English));
}

FText CyberlaneWords::SayFormat(const char* Pattern, const cl::view::WordArgs& Args) {
  return CyberlaneUiText::Text(CyberlaneWordsState::Get().format(Pattern, Args));
}

FText CyberlaneWords::SayCount(double N, int32 Decimals, const char* One, const char* Other, const cl::view::WordArgs& Args) {
  return CyberlaneUiText::Text(CyberlaneWordsState::Get().count(N, Decimals, One, Other, Args));
}

FString CyberlaneWords::Upper(const FString& Text) {
  FString Out = Text;
  bool bOwnI = false;
  for (const auto& [Small, Large] : CyberlaneWordsState::Get().capitals()) {
    Out.ReplaceInline(*CyberlaneUiText::String(Small), *CyberlaneUiText::String(Large), ESearchCase::CaseSensitive);
    bOwnI = bOwnI || Small == "i";
  }
  // On a Turkish computer the engine's rule would make English "SETTİNGS".
  if (!bOwnI) Out.ReplaceInline(TEXT("i"), TEXT("I"), ESearchCase::CaseSensitive);
  return FText::FromString(MoveTemp(Out)).ToUpper().ToString();
}

FText CyberlaneWords::Upper(const FText& Text) {
  return FText::FromString(Upper(Text.ToString()));
}
