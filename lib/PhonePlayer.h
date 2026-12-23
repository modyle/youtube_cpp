#pragma once
// C++/CX. Attach view() once. Call all methods on the UI thread.
class PhonePlayer {
    Windows::UI::Xaml::Controls::MediaElement^ media;
public:
    PhonePlayer();
    Windows::UI::Xaml::Controls::MediaElement^ view();
    void open(Platform::String^ url);
    void toggle();
    void seek(double seconds);
    void close();
};
