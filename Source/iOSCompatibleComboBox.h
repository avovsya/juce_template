#pragma once

// iOSCompatibleComboBox — drop-in alternative to juce::ComboBox for iOS hosts.
// Reference: Morph Source/IOSCompatibleComboBox.h / .mm
//
// =====================================================================
// WHY THIS CLASS EXISTS
// =====================================================================
//
// juce::ComboBox displays its dropdown via juce::PopupMenu. PopupMenu lives in
// the JUCE peer hierarchy. Inside an iOS AUv3 plugin the JUCE view is hosted
// inside the host application's UIView tree — and PopupMenu can fail to find
// a place to display itself, resulting in unresponsive or invisible
// dropdowns. (Standalone iOS apps don't have this problem.)
//
// The fix is to drop down a native iOS menu: a UIButton configured with
// `showsMenuAsPrimaryAction = YES` plus a UIMenu of items. The native menu
// is presented by UIKit so it always finds an anchor.
//
// =====================================================================
// HOW THE FULL IMPLEMENTATION WORKS
// =====================================================================
//
// macOS: this class derives from juce::ComboBox and forwards everything —
//        no native code, no extra cost.
//
// iOS:   this class derives from juce::Component. A .mm file (Objective-C++)
//        owns a UIButton instance, syncs it into the JUCE peer's UIView
//        whenever the bounds / state change, and bridges UIMenu actions
//        back into the JUCE-side `onChange` callback. JUCE's paint() draws
//        the visual appearance (background, arrow), and the UIButton sits
//        invisibly on top to catch taps and present the menu.
//
//        The .mm file must reference the JUCE peer's NSView/UIView via
//        `getPeer()->getNativeHandle()`. Hide the UIButton whenever a JUCE
//        modal overlay is shown above the editor (otherwise taps fall
//        through the overlay).
//
// =====================================================================
// TEMPLATE NOTE
// =====================================================================
//
// The template only needs the *interface* to compile. We provide a macOS-
// only implementation by deriving from juce::ComboBox so the surface area is
// usable today. When you port to iOS, add a .mm file mirroring Morph's
// IOSCompatibleComboBox.mm and switch the parent class via JUCE_IOS.

#include <JuceHeader.h>

#if JUCE_IOS
// On iOS we keep the same API but a different parent class would be used in
// a real port (juce::Component + a UIButton overlay). The template doesn't
// build for iOS by default — see CMakeLists.txt option BUILD_FOR_IOS.
class iOSCompatibleComboBox : public juce::ComboBox
{
public:
    using juce::ComboBox::ComboBox;
};
#else
class iOSCompatibleComboBox : public juce::ComboBox
{
public:
    using juce::ComboBox::ComboBox;
};
#endif
