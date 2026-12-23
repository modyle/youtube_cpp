#include <windows.h>
#include <initializer_list>
#include "PhonePlayer.h"
#include "TinyJson.h"
using namespace Platform;
using namespace Windows::Foundation;
using namespace Windows::UI::Xaml;
using namespace Windows::UI::Xaml::Controls;
using namespace Windows::UI::Xaml::Media;
using namespace Windows::Phone::UI::Input;
#include "RangeStream.h"
#include "Shell.h"
namespace Tube {
Shell* shell;
ref class App sealed : Application {
protected:
    virtual void OnLaunched(Windows::ApplicationModel::Activation::LaunchActivatedEventArgs^ args) override {
        if(!shell)shell=new Shell();
        Window::Current->Activate();
        shell->launch(args->Arguments);
    }
};
}
[MTAThread]
int main(Array<String^>^){
    Application::Start(ref new ApplicationInitializationCallback([](ApplicationInitializationCallbackParams^){ref new Tube::App();}));
    return 0;
}
