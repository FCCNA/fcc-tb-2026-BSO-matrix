//
// Created by dboccanfuso on 3/4/26.
//

#include "DetectorConstruction.hh"

#include "G4Material.hh"
#include "G4NistManager.hh"
#include "G4Box.hh"
#include "G4RotationMatrix.hh"
#include "G4LogicalVolume.hh"
#include "G4PVPlacement.hh"
#include "G4SDManager.hh"
#include "G4VisAttributes.hh"
#include "G4Colour.hh"
#include "G4SystemOfUnits.hh"
#include "G4Exception.hh"
#include "G4UnitsTable.hh"
#include "G4PhysicalVolumeStore.hh"

#include "VirtualDetectorSD.hh"

DetectorConstruction::DetectorConstruction() {
    G4cout << "### DetectorConstruction instantiated ###" << G4endl;
    fMessenger = new DetectorConstructionMessenger(this);
}

DetectorConstruction::~DetectorConstruction() {
    delete fMessenger;
}

void DetectorConstruction::DefineMaterials() {
    if (G4Material::GetMaterial("BSO", false)) return;   // already defined
    auto* nist = G4NistManager::Instance();
    G4Element* Ar = nist->FindOrBuildElement("Ar");
    G4Element* O  = nist->FindOrBuildElement("O");
    G4Element* Bi = nist->FindOrBuildElement("Bi");
    G4Element* Si = nist->FindOrBuildElement("Si");
    G4Element* Pb = nist->FindOrBuildElement("Pb");
    G4Element* W  = nist->FindOrBuildElement("W");

    auto* MMGas = new G4Material("MMGas", 1.80*mg/cm3, 2);
    MMGas->AddElement(Ar, 90*perCent);
    MMGas->AddMaterial(nist->FindOrBuildMaterial("G4_CARBON_DIOXIDE"), 10*perCent);

    auto* BSO = new G4Material("BSO", 6.80*g/cm3, 3);
    BSO->AddElement(Bi, 4);
    BSO->AddElement(Si, 3);
    BSO->AddElement(O, 12);

    auto* PWO = new G4Material("PWO", 8.28*g/cm3, 3);
    PWO->AddElement(Pb, 1);
    PWO->AddElement(W, 1);
    PWO->AddElement(O, 4);
}

G4Material* DetectorConstruction::GetMaterial(const G4String& name) const {
    G4Material* mat = G4Material::GetMaterial(name, false);
    if (!mat) mat = G4NistManager::Instance()->FindOrBuildMaterial(name);
    if (!mat) {
        G4ExceptionDescription msg;
        msg << "Material '" << name << "' unknown: use BSO, PWO, MMGas or a NIST name (G4_...)";
        G4Exception("DetectorConstruction::GetMaterial", "Geom001", FatalException, msg);
    }
    return mat;
}

void DetectorConstruction::CheckAllOverlaps() const {
    // Placements are created without the built-in check (which prints one line per
    // volume); here every volume is checked and only overlaps are reported,
    // unless /testbeam/setVerbose true is used.
    G4int nChecked = 0, nOverlaps = 0;
    for (auto* pv : *G4PhysicalVolumeStore::GetInstance()) {
        if (pv->GetMotherLogical() == nullptr) continue;   // world
        ++nChecked;
        if (pv->CheckOverlaps(1000, 0., fVerbose)) ++nOverlaps;
    }
    G4cout << "### Overlap check: " << nChecked << " volumes, " << nOverlaps << " overlaps" << G4endl;
}

void DetectorConstruction::PrintCrystals() const {
    G4cout << "### Calorimeter: " << fCrystals.size() << " crystals" << G4endl;
    for (const auto& c : fCrystals) {
        G4cout << "  " << c.matrix << " copy " << c.copyNo << " " << c.material
               << " size " << G4BestUnit(G4ThreeVector(c.sizeX, c.sizeY, c.length), "Length")
               << " centre " << G4BestUnit(c.centre, "Length") << G4endl;
    }
}

G4VPhysicalVolume* DetectorConstruction::Construct() {
    const G4bool checkOverlaps = false;   // done once at the end, see CheckAllOverlaps()
    DefineMaterials();

    G4Material* Steel   = GetMaterial("G4_STAINLESS-STEEL");
    G4Material* Copper  = GetMaterial("G4_Cu");
    G4Material* Kapton  = GetMaterial("G4_KAPTON");
    G4Material* Glass   = GetMaterial("G4_GLASS_PLATE");
    G4Material* MMGas   = GetMaterial("MMGas");
    G4Material* Plastic = GetMaterial("G4_PLASTIC_SC_VINYLTOLUENE");
    G4Material* Air     = GetMaterial("G4_AIR");
    G4Material* Vacuum  = GetMaterial("G4_Galactic");

    // World
    auto* worldSolid = new G4Box("World", 1.*m, 1.*m, 2.*m);
    auto* worldLogic = new G4LogicalVolume(worldSolid, Air, "World");
    worldLogic->SetVisAttributes(G4VisAttributes::GetInvisible());
    auto* worldPhys = new G4PVPlacement(nullptr, G4ThreeVector(), worldLogic, "World",
                                        nullptr, false, 0, checkOverlaps);

    // Rotations of the two stations (owned by the placements' lifetime)
    auto* station1Rotation = new G4RotationMatrix;
    station1Rotation->rotateX(fStation1AngleX);
    station1Rotation->rotateY(fStation1AngleY);
    auto* station2Rotation = new G4RotationMatrix;
    station2Rotation->rotateX(fStation2AngleX);
    station2Rotation->rotateY(fStation2AngleY);

    // ---------------- MicroMegas
    const G4double mmX = 10.*cm;
    const G4double mmY = 10.*cm;
    const G4double tKapton1 = 120.*um;
    const G4double tCopper1 = 13.*um;
    const G4double tGas     = 5.0*mm;
    const G4double tKapton2 = 60.*um;
    const G4double tCopper2 = 13.*um;
    const G4double tGlass   = 1.6*mm;
    const G4double tCopper3 = 13.*um;
    const G4double mmZ = tKapton1 + tCopper1 + tGas + tKapton2 + tCopper2 + tGlass + tCopper3;
    auto* micromegasSolid = new G4Box("MicroMegas", mmX/2, mmY/2, mmZ/2);

    auto* micromegasLogic1 = new G4LogicalVolume(micromegasSolid, Vacuum, "MicroMegas1");
    auto* micromegasLogic2 = new G4LogicalVolume(micromegasSolid, Vacuum, "MicroMegas2");
    auto* micromegasVis = new G4VisAttributes(G4Colour::Yellow());
    micromegasVis->SetForceWireframe(true);
    micromegasLogic1->SetVisAttributes(micromegasVis);
    micromegasLogic2->SetVisAttributes(micromegasVis);

    auto buildMicromegasLayers = [&](G4LogicalVolume* motherLV, const G4String& prefix) {
        G4double zCursor = -mmZ/2.;
        auto placeLayer = [&](const G4String& name, G4Material* mat, G4double thickness, const G4Colour& color) {
            auto* solid = new G4Box(name + "S", mmX/2, mmY/2, thickness/2.);
            auto* logic = new G4LogicalVolume(solid, mat, name + "LV");
            auto* vis = new G4VisAttributes(color);
            vis->SetForceSolid(true);
            logic->SetVisAttributes(vis);
            new G4PVPlacement(nullptr, G4ThreeVector(0., 0., zCursor + thickness/2.), logic,
                              name + "PV", motherLV, false, 0, checkOverlaps);
            zCursor += thickness;
        };
        placeLayer(prefix + "_Kapton1", Kapton, tKapton1, G4Colour(1.0, 0.5, 0.0));
        placeLayer(prefix + "_Copper1", Copper, tCopper1, G4Colour::Brown());
        placeLayer(prefix + "_Gas",     MMGas,  tGas,     G4Colour::Cyan());
        placeLayer(prefix + "_Kapton2", Kapton, tKapton2, G4Colour(1.0, 0.5, 0.0));
        placeLayer(prefix + "_Copper2", Copper, tCopper2, G4Colour::Brown());
        placeLayer(prefix + "_Glass",   Glass,  tGlass,   G4Colour::Grey());
        placeLayer(prefix + "_Copper3", Copper, tCopper3, G4Colour::Brown());
    };
    buildMicromegasLayers(micromegasLogic1, "MM1");
    buildMicromegasLayers(micromegasLogic2, "MM2");

    if (fIsMM1) new G4PVPlacement(station1Rotation, G4ThreeVector(0., 0., fMM1Position), micromegasLogic1,
                                  "MicroMegas1Phys", worldLogic, false, 0, checkOverlaps);
    if (fIsMM2) new G4PVPlacement(station2Rotation, G4ThreeVector(0., 0., fMM2Position), micromegasLogic2,
                                  "MicroMegas2Phys", worldLogic, false, 1, checkOverlaps);

    // ---------------- Plastic scintillators
    auto* plasticSolid = new G4Box("Plastic", 5*cm, 5*cm, 0.5*cm);
    auto* plasticLogic1 = new G4LogicalVolume(plasticSolid, Plastic, "Plastic1");
    auto* plasticLogic2 = new G4LogicalVolume(plasticSolid, Plastic, "Plastic2");
    auto* plasticVis = new G4VisAttributes(G4Colour::White());
    plasticVis->SetForceSolid(true);
    plasticLogic1->SetVisAttributes(plasticVis);
    plasticLogic2->SetVisAttributes(plasticVis);
    if (fIsMM1) new G4PVPlacement(station1Rotation, G4ThreeVector(0., 0., fPlastic1Position), plasticLogic1,
                                  "Plastic1Phys", worldLogic, false, 0, checkOverlaps);
    if (fIsMM2) new G4PVPlacement(station2Rotation, G4ThreeVector(0., 0., fPlastic2Position), plasticLogic2,
                                  "Plastic2Phys", worldLogic, false, 1, checkOverlaps);

    // ---------------- Box
    auto* boxSolid = new G4Box("Box", 15*cm, 15*cm, 0.75*mm);
    auto* boxLogic = new G4LogicalVolume(boxSolid, Steel, "Box");
    auto* boxVis = new G4VisAttributes(G4Colour::Grey());
    boxVis->SetForceSolid(true);
    boxLogic->SetVisAttributes(boxVis);
    new G4PVPlacement(nullptr, G4ThreeVector(0., 0., fBoxPosition), boxLogic, "BoxPhys",
                      worldLogic, false, 0, checkOverlaps);

    // ---------------- Calorimeter: one placement per crystal (from /testbeam/calo/addCrystal)
    if (fCrystals.empty()) {
        G4Exception("DetectorConstruction::Construct", "Geom002", JustWarning,
                    "No calorimeter crystal defined: use /testbeam/calo/addCrystal before /run/initialize.");
    }
    if (fVerbose) PrintCrystals();
    else G4cout << "### Calorimeter: " << fCrystals.size() << " crystals" << G4endl;
    for (const auto& c : fCrystals) {
        const G4bool isFront = (c.matrix == "front");
        const G4String tag = (isFront ? "Front" : "Rear") + std::to_string(c.copyNo);
        auto* solid = new G4Box("Calo_" + tag + "S", c.sizeX/2, c.sizeY/2, c.length/2);
        auto* logic = new G4LogicalVolume(solid, GetMaterial(c.material), "Calo_" + tag + "LV");
        G4Colour colour = G4Colour::Grey();
        if (c.material == "BSO") colour = G4Colour(0.2, 0.4, 1.0);
        else if (c.material == "PWO") colour = G4Colour(0.2, 0.8, 0.2);
        logic->SetVisAttributes(new G4VisAttributes(colour));
        // names FrontCellPV / RearCellPV are used by SteppingAction (match on "CellPV")
        new G4PVPlacement(nullptr, c.centre, logic, isFront ? "FrontCellPV" : "RearCellPV",
                          worldLogic, false, c.copyNo, checkOverlaps);
    }

    // ---------------- Virtual detectors
    auto* virtualDetectorSolid = new G4Box("VirtualDetector", 10*cm, 10*cm, 0.25*mm);
    virtualDetectorLogic1 = new G4LogicalVolume(virtualDetectorSolid, Air, "VirtualDetector1");
    virtualDetectorLogic2 = new G4LogicalVolume(virtualDetectorSolid, Air, "VirtualDetector2");
    virtualDetectorLogic3 = new G4LogicalVolume(virtualDetectorSolid, Air, "VirtualDetector3");
    auto* virtualDetectorVis = new G4VisAttributes(G4Colour::White());
    virtualDetectorLogic1->SetVisAttributes(virtualDetectorVis);
    virtualDetectorLogic2->SetVisAttributes(virtualDetectorVis);
    virtualDetectorLogic3->SetVisAttributes(virtualDetectorVis);
    new G4PVPlacement(station1Rotation, G4ThreeVector(0., 0., fVDet1Position), virtualDetectorLogic1,
                      "VirtualDetector1", worldLogic, false, 0, checkOverlaps);
    new G4PVPlacement(station2Rotation, G4ThreeVector(0., 0., fVDet2Position), virtualDetectorLogic2,
                      "VirtualDetector2", worldLogic, false, 1, checkOverlaps);
    new G4PVPlacement(nullptr, G4ThreeVector(0., 0., fVDet3Position), virtualDetectorLogic3,
                      "VirtualDetector3", worldLogic, false, 2, checkOverlaps);

    if (fCheckOverlaps) CheckAllOverlaps();
    return worldPhys;
}

void DetectorConstruction::ConstructSDandField() {
    auto* virtualDetector = new VirtualDetector("VirtualDetector");
    G4SDManager::GetSDMpointer()->AddNewDetector(virtualDetector);
    SetSensitiveDetector(virtualDetectorLogic1, virtualDetector);
    SetSensitiveDetector(virtualDetectorLogic2, virtualDetector);
    SetSensitiveDetector(virtualDetectorLogic3, virtualDetector);
}
