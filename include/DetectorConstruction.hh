//
// Created by dboccanfuso on 3/4/26.
//
// Geometria costruita in C++ e configurata tramite i comandi UI di
// DetectorConstructionMessenger (/testbeam/...). Le macro con questi comandi
// sono scritte da steering_file.py a partire da geometry/geometry.xml.
//

#ifndef TBMICROMEGAS_DETECTORCONSTRUCTION_HH
#define TBMICROMEGAS_DETECTORCONSTRUCTION_HH

#include "DetectorConstructionMessenger.hh"
#include "G4VUserDetectorConstruction.hh"
#include "G4ThreeVector.hh"
#include "G4SystemOfUnits.hh"
#include "globals.hh"

#include <vector>

class G4VPhysicalVolume;
class G4LogicalVolume;
class G4Material;

/// Un cristallo del calorimetro: posizione del centro nel sistema del mondo
struct CaloCrystal {
    G4String matrix;     // "front" o "rear"
    G4int    copyNo;     // numero di copia (es. row*ncols + col)
    G4String material;   // BSO, PWO o materiale NIST G4_...
    G4double sizeX, sizeY, length;
    G4ThreeVector centre;
};

class DetectorConstruction : public G4VUserDetectorConstruction
{
public:
    DetectorConstruction();
    ~DetectorConstruction() override;
    G4VPhysicalVolume* Construct() override;
    void ConstructSDandField() override;

    // stazioni del tracciamento
    void SetIsMicroMegas1(G4bool v) { fIsMM1 = v; }
    void SetMicroMegas1Position(G4double v) { fMM1Position = v; }
    void SetPlastic1Position(G4double v) { fPlastic1Position = v; }
    void SetVDet1Position(G4double v) { fVDet1Position = v; }
    void SetIsMicroMegas2(G4bool v) { fIsMM2 = v; }
    void SetMicroMegas2Position(G4double v) { fMM2Position = v; }
    void SetPlastic2Position(G4double v) { fPlastic2Position = v; }
    void SetVDet2Position(G4double v) { fVDet2Position = v; }
    void SetBoxPosition(G4double v) { fBoxPosition = v; }
    void SetVDet3Position(G4double v) { fVDet3Position = v; }
    void SetStation1AngleX(G4double v) { fStation1AngleX = v; }
    void SetStation1AngleY(G4double v) { fStation1AngleY = v; }
    void SetStation2AngleX(G4double v) { fStation2AngleX = v; }
    void SetStation2AngleY(G4double v) { fStation2AngleY = v; }
    void SetCheckOverlaps(G4bool v) { fCheckOverlaps = v; }

    // calorimetro
    void ClearCrystals() { fCrystals.clear(); }
    void AddCrystal(const CaloCrystal& c) { fCrystals.push_back(c); }
    void PrintCrystals() const;

private:
    void DefineMaterials();
    G4Material* GetMaterial(const G4String& name) const;

    DetectorConstructionMessenger* fMessenger{nullptr};

    G4LogicalVolume* virtualDetectorLogic1{nullptr};
    G4LogicalVolume* virtualDetectorLogic2{nullptr};
    G4LogicalVolume* virtualDetectorLogic3{nullptr};

    G4bool   fCheckOverlaps{true};
    G4bool   fIsMM1{true};
    G4double fMM1Position = 0.0*cm;
    G4double fPlastic1Position = -1.5*cm;
    G4double fVDet1Position = -0.6*cm;
    G4bool   fIsMM2{true};
    G4double fMM2Position = 30.0*cm;
    G4double fPlastic2Position = 28.5*cm;
    G4double fVDet2Position = 29.4*cm;
    G4double fBoxPosition = 60.0*cm;
    G4double fVDet3Position = 78.9*cm;

    G4double fStation1AngleX = 0;
    G4double fStation1AngleY = 0;
    G4double fStation2AngleX = 0;
    G4double fStation2AngleY = 0;

    std::vector<CaloCrystal> fCrystals;
};

#endif //TBMICROMEGAS_DETECTORCONSTRUCTION_HH
