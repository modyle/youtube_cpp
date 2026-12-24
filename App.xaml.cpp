#include "pch.h"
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

using namespace Windows::ApplicationModel::Activation;

namespace Tube
{
Shell* shell = nullptr;

App::App()
{
    InitializeComponent();
}

void App::OnLaunched(LaunchActivatedEventArgs^ args)
{
    if (!shell) shell = new Shell();
    Window::Current->Activate();
    shell->launch(args->Arguments);
}
}
