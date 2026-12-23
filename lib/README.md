Copy either header and matching static library to another project. ARM builds target MSVC 18 (v120), /MD, Windows Phone App 8.1. PhonePlayer requires /ZW and the XAML UI thread. TinyJson.x86.lib is for desktop tests only.

TinyJson validates UTF-16 in place with a depth limit of 64. Use tj_first and tj_next for array traversal, tj_field for object lookup and tj_string to decode strings. See ../tests/json.cpp.

PhonePlayer owns a MediaElement with native transport controls. Add player.view() to a panel, subscribe to MediaFailed on that element, call open with a playable URI, seek with a relative offset in seconds and close when leaving the page.

The author grants permission to use, copy, link and redistribute these binary libraries and their interface headers, including independently and in GPL applications, without warranty. Implementation sources are outside this repository.
