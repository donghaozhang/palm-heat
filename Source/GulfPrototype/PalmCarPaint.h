#pragma once

#include "CoreMinimal.h"

class APalmVehicle;
class UMaterialInstanceDynamic;
class UStaticMeshComponent;
class UTexture;
struct FPalmPackRow;

// The finer surfaces of the cars: deeper metallic paint, rubber with ribs and dust, tinted panes with a black border, hide and carbon that take the light as they should.
// Every material keeps its old values beside the new ones, so palm.CarSurface goes from one to the other at once; nothing is done from picture to picture.
class FPalmCarSurface
{
public:
    static bool IsOn();

    /** What it has at this moment are its old values. Null: nothing happens. */
    explicit FPalmCarSurface(UMaterialInstanceDynamic* Of);
    /** Keeps them and puts on those that the switch asks for. */
    ~FPalmCarSurface();
    FPalmCarSurface(const FPalmCarSurface&) = delete;
    FPalmCarSurface& operator=(const FPalmCarSurface&) = delete;

    FPalmCarSurface& Number(const TCHAR* Name, float New);
    /** Parts: how many of the four are ours, from the first; the rest belongs to the weather and stays what it is. */
    FPalmCarSurface& Colour(const TCHAR* Name, const FLinearColor& New, int32 Parts = 4);
    FPalmCarSurface& Picture(const TCHAR* Name, UTexture* New);

    /** So much of the new value of a colour is left, 0 to 1: the rain. The switch still finds its way back. */
    static void Dim(UMaterialInstanceDynamic* Of, const TCHAR* Name, float Share);

private:
    int32 Index = INDEX_NONE;
};

// No two cars of the traffic alike: a colour, how old the paint is, now and then a door from another car, luggage on the tail and a bar before the grille.
// All by the number of the car, so a street looks the same in every session. Done once, while the cars are made. palm.CarPaint 0: as from the factory.
struct FPalmCarPaint
{
    static bool IsOn();

    /** How many of this model there are for one of an ordinary one: more plain cars, fewer strong ones. 1 for all when it is off. */
    static float Share(const TCHAR* Model);

    /** Cabs, police cars, trucks and his Ronin keep what they have. */
    void Dress(APalmVehicle& V);

    /** What came of it, one line in the log. */
    void Tell() const;

    /** What PalmCarBody has to know of a car to put a better paint and small parts on it. */
    enum class EAge : uint8 { Factory, New, Middling, Old };
    struct FSkin
    {
        const FPalmPackRow* Row = nullptr;          // null: it is not one of those made of a body and two doors
        UStaticMeshComponent* Pieces[3] = {};       // the body, the left door, the right one
        float Hurt = 0.f;                           // 0 whole; another number after every dent
        bool bDented = false;                       // its materials have been told of dents, and move
        EAge Age = EAge::Factory;
        bool bLoaded = false;                       // it carries something on its back
        bool bPlateAhead = false;                   // it has a plate on the front bumper, too
    };
    static FSkin SkinOf(const APalmVehicle& V);

    /** One more car, to look at: it stands there and faces that way. Null: there is no such model. */
    static APalmVehicle* Park(UWorld& World, const TCHAR* Model, const FVector& Ground, double Yaw);

private:
    int32 Cars = 0, Old = 0, Doors = 0, Luggage = 0, Bars = 0, Plates = 0;
    uint32 Colours = 0;     // a bit for each that was used
};
