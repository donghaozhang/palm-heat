// Included by PalmController.cpp. Legacy input still owns all gameplay actions:
// feed the existing bindings so shop, boarding, weapon and camera rules stay shared.
#include "GameFramework/PlayerInput.h"
#include "PalmMantisPawn.h"

namespace PalmPad
{
static FKey Action(const FKey& Button, const APalmVehicle* Vehicle)
{
    if (Button == EKeys::Gamepad_FaceButton_Top) return EKeys::F;
    if (Button == EKeys::Gamepad_FaceButton_Bottom) return EKeys::SpaceBar;
    if (Button == EKeys::Gamepad_DPad_Left) return EKeys::V;
    if (Vehicle)
    {
        if (Vehicle->IsA<APalmMantisPawn>())
        {
            if (Button == EKeys::Gamepad_LeftShoulder) return EKeys::RightMouseButton;
            if (Button == EKeys::Gamepad_RightShoulder) return EKeys::LeftMouseButton;
            if (Button == EKeys::Gamepad_FaceButton_Right) return EKeys::C;
        }
        if (Button == EKeys::Gamepad_FaceButton_Left) return EKeys::V;
        if (Button == EKeys::Gamepad_FaceButton_Right)
            return Vehicle->GetVehicleKind() == EPalmVehicleKind::Helicopter ? EKeys::LeftControl : EKeys::H;
        if (Button == EKeys::Gamepad_LeftShoulder) return EKeys::C;
        if (Button == EKeys::Gamepad_RightShoulder) return EKeys::G;
        if (Button == EKeys::Gamepad_RightThumbstick) return EKeys::Home;
        if (Button == EKeys::Gamepad_LeftThumbstick) return EKeys::H;
        if (Button == EKeys::Gamepad_DPad_Right) return EKeys::N;
        if (Button == EKeys::Gamepad_DPad_Down) return EKeys::Y;
    }
    else
    {
        if (Button == EKeys::Gamepad_FaceButton_Left) return EKeys::R;
        if (Button == EKeys::Gamepad_FaceButton_Right) return EKeys::C;
        if (Button == EKeys::Gamepad_LeftTrigger) return EKeys::RightMouseButton;
        if (Button == EKeys::Gamepad_RightTrigger) return EKeys::LeftMouseButton;
        if (Button == EKeys::Gamepad_LeftShoulder) return EKeys::MouseScrollDown;
        if (Button == EKeys::Gamepad_RightShoulder) return EKeys::MouseScrollUp;
        if (Button == EKeys::Gamepad_LeftThumbstick) return EKeys::LeftShift;
        if (Button == EKeys::Gamepad_RightThumbstick) return EKeys::Z;
        if (Button == EKeys::Gamepad_DPad_Right) return EKeys::E;
        if (Button == EKeys::Gamepad_DPad_Down) return EKeys::Q;
    }
    return EKeys::Invalid;
}
}

void APalmController::ReleasePad()
{
    for (const auto& Pair : Pad.Held)
        Super::InputKey(FInputKeyEventArgs::CreateSimulated(Pair.Value, IE_Released, 0.f));
    Pad.Held.Reset();
    Pad.bWaitForTriggers = GetInputAnalogKeyState(EKeys::Gamepad_LeftTriggerAxis) > .04f ||
                           GetInputAnalogKeyState(EKeys::Gamepad_RightTriggerAxis) > .04f;
}

bool APalmController::HandlePad(const FInputKeyEventArgs& Params)
{
    const FKey& Button = Params.Key;
    const bool Press = Params.Event == IE_Pressed;
    if (!Button.IsGamepadKey())
    {
        // Re-capturing the pointer as the map closes can send a large mouse
        // delta. Only an intentional button press changes gameplay prompts.
        if (!Params.IsSimulatedInput() && Press)
            Pad.bActive = false;
        return false;
    }
    if (Press || (Params.Event == IE_Axis && FMath::Abs(Params.AmountDepressed) > .28f && !Params.IsSimulatedInput()))
        Pad.bActive = true;
    if (Params.Event == IE_Axis) return false; // left stick, vehicle orbit and map use native axes
    if (Params.Event == IE_Released)
    {
        FKey Bound;
        if (Pad.Held.RemoveAndCopyValue(Button, Bound))
        {
            Super::InputKey(FInputKeyEventArgs::CreateSimulated(Bound, IE_Released, 0.f));
            return true;
        }
        return false;
    }
    if (!Press) return Pad.Held.Contains(Button);
    if (Screen == EPalmScreen::Map) return false;
    if (Button == EKeys::Gamepad_Special_Right) { TogglePause(); return true; }
    if (Screen != EPalmScreen::Playing)
    {
        if (Button == EKeys::Gamepad_FaceButton_Bottom) StartPlay();
        else if (Button == EKeys::Gamepad_FaceButton_Right && Screen != EPalmScreen::Title) TogglePause();
        else if (Button == EKeys::Gamepad_DPad_Up || Button == EKeys::Gamepad_LeftStick_Up) MenuUp();
        else if (Button == EKeys::Gamepad_DPad_Down || Button == EKeys::Gamepad_LeftStick_Down) MenuDown();
        else if (Button == EKeys::Gamepad_DPad_Left || Button == EKeys::Gamepad_LeftStick_Left) MenuLeft();
        else if (Button == EKeys::Gamepad_DPad_Right || Button == EKeys::Gamepad_LeftStick_Right) MenuRight();
        return true;
    }
    if (IsPaused() || !GetPawn()) return true;
    const APalmVehicle* Car = Cast<APalmVehicle>(GetPawn());
    if (Pad.bDriving != (Car != nullptr)) { ReleasePad(); Pad.bDriving = Car != nullptr; }
    const bool Aiming=!Car && Pad.Held.Contains(EKeys::Gamepad_LeftTrigger);
    const FKey Action = Aiming && Button==EKeys::Gamepad_RightShoulder ? EKeys::G :
                        Aiming && Button==EKeys::Gamepad_LeftShoulder ? EKeys::N :
                        Aiming && Button==EKeys::Gamepad_DPad_Down ? EKeys::BackSpace : PalmPad::Action(Button, Car);
    if (!Action.IsValid()) return false;
    if (!Pad.Held.Contains(Button))
    {
        NoteKey(Action);
        Pad.Held.Add(Button, Action);
        Super::InputKey(FInputKeyEventArgs::CreateSimulated(Action, IE_Pressed, 1.f));
    }
    return true;
}

void APalmController::TickPad(float Dt)
{
    if (!PlayerInput) return;
    const bool Driving = Cast<APalmVehicle>(GetPawn()) != nullptr;
    if (Pad.bDriving != Driving) { ReleasePad(); Pad.bDriving = Driving; }
    const bool Live = Screen == EPalmScreen::Playing && !IsPaused();
    if (Pad.bWaitForTriggers && GetInputAnalogKeyState(EKeys::Gamepad_LeftTriggerAxis) <= .04f &&
        GetInputAnalogKeyState(EKeys::Gamepad_RightTriggerAxis) <= .04f) Pad.bWaitForTriggers = false;

    // GulfForward is shared with walking. Register the two pedals on this player's
    // input only while in a vehicle so shooting on foot can never cause movement.
    const bool Pedals = Live && Driving && !Pad.bWaitForTriggers;
    if (Pad.bDriveAxes != Pedals)
    {
        const FInputAxisKeyMapping Gas(TEXT("GulfForward"), EKeys::Gamepad_RightTriggerAxis, 1.f);
        const FInputAxisKeyMapping Reverse(TEXT("GulfForward"), EKeys::Gamepad_LeftTriggerAxis, -1.f);
        if (Pedals) { PlayerInput->AddAxisMapping(Gas); PlayerInput->AddAxisMapping(Reverse); }
        else { PlayerInput->RemoveAxisMapping(Gas); PlayerInput->RemoveAxisMapping(Reverse); }
        Pad.bDriveAxes = Pedals;
    }

    // Vehicle orbit already reads the right stick in FPalmDriveCamPort.
    if (!Live || Driving) return;
    const AGulfCharacter* Walker = Cast<AGulfCharacter>(GetPawn());
    if (!Walker || Walker->IsDead() || Walker->IsWeaponWheelOpen()) return;
    const auto Curve = [](float V) { return V * (.35f + .65f * FMath::Abs(V)); };
    const float Rate = FMath::Clamp(Dt, 0.f, .05f) * (Walker->IsAiming() ? .45f : 1.f);
    // The project uses 2.5 and -2.5 as its yaw and pitch input scales.
    AddYawInput(68.f * Rate * Curve(GetInputAnalogKeyState(EKeys::Gamepad_RightX)));
    AddPitchInput(-36.f * Rate * Curve(GetInputAnalogKeyState(EKeys::Gamepad_RightY)));
}
