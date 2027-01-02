// The widgets' lookup with a language of the test's own: a folder written for it, as somebody who adds a language would
// make one. What the lookup itself does is held by native/tests/client/words.test.cpp; here it is the way into FText,
// the capitals of the engine and a panel that says its texts when it is built.
#include "CyberlaneWords.h"

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS && CYBERLANE_NATIVE_CLIENT

#include "Common/UiText.h"
#include "HAL/FileManager.h"
#include "Menu/MenuParts.h"
#include "Misc/FileHelper.h"
#include "Misc/Guid.h"
#include "Misc/Paths.h"
#include "Shop/ShopParts.h"
#include "Widgets/Text/STextBlock.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCyberlaneWordsTest, "Cyberlane.UI.Words", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

namespace WordsTest {

/** The words of a language whose texts and capitals are given, from files that are gone again when they are read. */
static std::shared_ptr<cl::view::Words> Make(const TCHAR* Capitals, const TCHAR* Texts) {
  const FString Content = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("Automation") / FGuid::NewGuid().ToString());
  const FString Folder = Content / TEXT("locales/eo");
  const auto Write = [&Folder](const TCHAR* Name, const FString& Text) {
    FFileHelper::SaveStringToFile(Text, *(Folder / Name), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
  };
  Write(TEXT("language.json"), FString::Printf(TEXT("{\"format\": 1, \"name\": \"Esperanto\", \"plurals\": {\"one\": \"n = 1\"}, \"capitals\": {%s}}"), Capitals));
  Write(TEXT("menu.json"), Texts);
  cl::view::WordsConfig Config;
  Config.contentDir = TCHAR_TO_UTF8(*Content);
  Config.forced = "eo";
  std::shared_ptr<cl::view::Words> Words = cl::view::Words::create(Config);
  IFileManager::Get().DeleteDirectory(*Content, false, true);
  return Words;
}

/** Every text shown below a widget, one per line. */
static void Texts(const TSharedRef<SWidget>& Widget, FString& Out) {
  if (Widget->GetType() == TEXT("STextBlock")) Out += StaticCastSharedRef<STextBlock>(Widget)->GetText().ToString() + TEXT("\n");
  FChildren* Children = Widget->GetChildren();
  for (int32 Index = 0; Index < Children->Num(); ++Index) Texts(Children->GetChildAt(Index), Out);
}

/** The settings panel of the main menu as it is built now. */
static FString Panel() {
  const cl::view::Frame Frame;
  FCyberlaneUiContext Context = FCyberlaneUiContext::ForPicture(Frame, FVector2D(1920., 1080.));
  FString Out;
  Texts(CyberlaneMenu::MakeSettingsPanel(Context, false), Out);
  return Out;
}

}  // namespace WordsTest

bool FCyberlaneWordsTest::RunTest(const FString&) {
  using namespace CyberlaneWords;
  // The words of a running game would come back; in a headless test there are none.
  ON_SCOPE_EXIT { Use(nullptr); };
  Use(nullptr);
  TestEqual(TEXT("English comes back as it went in"), Say("Camera pan speed").ToString(), FString(TEXT("Camera pan speed")));
  TestEqual(TEXT("an English pattern"), SayFormat("Join {server}", {{"server", "{server}"}}).ToString(), FString(TEXT("Join {server}")));
  TestEqual(TEXT("English for one"), SayCount(1, 0, "{n} seat", "{n} seats").ToString(), FString(TEXT("1 seat")));
  TestEqual(TEXT("letters with marks in capitals"), Upper(FString(TEXT("T\u00FCrme \u017Eluna"))), FString(TEXT("T\u00DCRME \u017DLUNA")));
  TestEqual(TEXT("Cyrillic in capitals"), Upper(FString(TEXT("\u0438\u0433\u0440\u0430"))), FString(TEXT("\u0418\u0413\u0420\u0410")));
  TestEqual(TEXT("sharp s by the general rule"), Upper(FString(TEXT("Gr\u00F6\u00DFe"))), FString(TEXT("GR\u00D6SSE")));
  TestEqual(TEXT("English i on every computer"), Upper(FString(TEXT("Settings"))), FString(TEXT("SETTINGS")));
  const FString English = WordsTest::Panel();
  TestTrue(TEXT("the panel in English"), English.Contains(TEXT("Camera pan speed")) && English.Contains(TEXT("Credits")));

  const uint32 Before = Revision();
  Use(WordsTest::Make(TEXT("\"\u00DF\": \"\u1E9E\", \"i\": \"\u0130\""),
                      TEXT("{\"Camera pan speed\": \"Rapido\", \"Credits|acknowledgements\": \"Dankon\", \"Join {server}\": \"{server}: aligi\", ")
                      TEXT("\"{n} seats\": {\"one\": \"unu\", \"other\": \"{n} sidlokoj\"}}")));
  TestNotEqual(TEXT("the screens are to be built anew"), Revision(), Before);
  TestEqual(TEXT("a text"), Say("Camera pan speed").ToString(), FString(TEXT("Rapido")));
  TestEqual(TEXT("a text of its place"), SayIn("acknowledgements", "Credits").ToString(), FString(TEXT("Dankon")));
  TestEqual(TEXT("the same word elsewhere"), Say("Credits").ToString(), FString(TEXT("Credits")));
  TestEqual(TEXT("a pattern"), SayFormat("Join {server}", {{"server", "Relay"}}).ToString(), FString(TEXT("Relay: aligi")));
  TestEqual(TEXT("a form without its number"), SayCount(1, 0, "{n} seat", "{n} seats").ToString(), FString(TEXT("unu")));
  TestEqual(TEXT("a number"), SayCount(7, 0, "{n} seat", "{n} seats").ToString(), FString(TEXT("7 sidlokoj")));
  TestEqual(TEXT("the language's own capitals"), Upper(FString(TEXT("Gr\u00F6\u00DFi"))), FString(TEXT("GR\u00D6\u1E9E\u0130")));
  const FString Other = WordsTest::Panel();
  TestTrue(TEXT("the panel in the language"), Other.Contains(TEXT("Rapido")) && Other.Contains(TEXT("Dankon")) && !Other.Contains(TEXT("Camera pan speed")));
  TestTrue(TEXT("what the language lacks is English"), Other.Contains(TEXT("Move camera at screen edge")));

  // The shop's labels take their capitals from the same rule, also when the look changes and the text does not.
  const TSharedRef<SShopLabel> Label = SNew(SShopLabel).TransformPolicy(ETextTransformPolicy::ToUpper);
  Label->Show("Ma\xC3\x9F");
  TestEqual(TEXT("a label in capitals"), Label->GetText().ToString(), FString(TEXT("MA\u1E9E")));
  Label->SetTransformPolicy(ETextTransformPolicy::None);
  Label->Show("Ma\xC3\x9F");
  TestEqual(TEXT("and without"), Label->GetText().ToString(), FString(TEXT("Ma\u00DF")));
  return true;
}
#endif
