//
// Created by dboccanfuso on 3/4/26.
//

#include "DetectorConstructionMessenger.hh"
#include "DetectorConstruction.hh"

#include "G4UIdirectory.hh"
#include "G4UIcommand.hh"
#include "G4UIparameter.hh"
#include "G4UIcmdWithADoubleAndUnit.hh"
#include "G4UIcmdWithABool.hh"
#include "G4UIcmdWithoutParameter.hh"

#include <initializer_list>
#include <sstream>

G4UIcmdWithADoubleAndUnit* DetectorConstructionMessenger::MakeLength(const G4String& name,
                                                                     const G4String& guidance,
                                                                     G4double defaultCm) {
    auto* cmd = new G4UIcmdWithADoubleAndUnit(name, this);
    cmd->SetGuidance(guidance);
    cmd->SetParameterName("z", false);
    cmd->SetDefaultValue(defaultCm);
    cmd->SetDefaultUnit("cm");
    cmd->SetUnitCategory("Length");
    cmd->AvailableForStates(G4State_PreInit);
    return cmd;
}

G4UIcmdWithADoubleAndUnit* DetectorConstructionMessenger::MakeAngle(const G4String& name,
                                                                    const G4String& guidance) {
    auto* cmd = new G4UIcmdWithADoubleAndUnit(name, this);
    cmd->SetGuidance(guidance);
    cmd->SetParameterName("angle", false);
    cmd->SetDefaultValue(0.);
    cmd->SetDefaultUnit("rad");
    cmd->SetUnitCategory("Angle");
    cmd->AvailableForStates(G4State_PreInit);
    return cmd;
}

DetectorConstructionMessenger::DetectorConstructionMessenger(DetectorConstruction *mydet) : fDetector(mydet)
{
    fCmdDir = new G4UIdirectory("/testbeam/");
    fCmdDir->SetGuidance("Geometry of the test beam (use before /run/initialize)");

    fIsMicroMegas1Cmd = new G4UIcmdWithABool("/testbeam/setMicroMegas1", this);
    fIsMicroMegas1Cmd->SetGuidance("Place station 1 (MicroMegas 1 + plastic 1)");
    fIsMicroMegas1Cmd->SetParameterName("isMM1", true);
    fIsMicroMegas1Cmd->SetDefaultValue(true);
    fIsMicroMegas1Cmd->AvailableForStates(G4State_PreInit);
    fMicroMegas1PositionCmd = MakeLength("/testbeam/setMicroMegas1Position", "z of the centre of MicroMegas 1", 0.0);
    fPlastic1PositionCmd = MakeLength("/testbeam/setPlastic1Position", "z of the centre of plastic scintillator 1", -1.5);
    fVDet1PositionCmd = MakeLength("/testbeam/setVirtualDetector1Position", "z of the centre of virtual detector 1", -0.6);

    fIsMicroMegas2Cmd = new G4UIcmdWithABool("/testbeam/setMicroMegas2", this);
    fIsMicroMegas2Cmd->SetGuidance("Place station 2 (MicroMegas 2 + plastic 2)");
    fIsMicroMegas2Cmd->SetParameterName("isMM2", true);
    fIsMicroMegas2Cmd->SetDefaultValue(true);
    fIsMicroMegas2Cmd->AvailableForStates(G4State_PreInit);
    fMicroMegas2PositionCmd = MakeLength("/testbeam/setMicroMegas2Position", "z of the centre of MicroMegas 2", 30.0);
    fPlastic2PositionCmd = MakeLength("/testbeam/setPlastic2Position", "z of the centre of plastic scintillator 2", 28.5);
    fVDet2PositionCmd = MakeLength("/testbeam/setVirtualDetector2Position", "z of the centre of virtual detector 2", 29.4);

    fBoxPositionCmd = MakeLength("/testbeam/setBoxPosition", "z of the centre of the steel box", 60.0);
    fVDet3PositionCmd = MakeLength("/testbeam/setVirtualDetector3Position", "z of the centre of virtual detector 3", 78.9);

    fStation1AngleXCmd = MakeAngle("/testbeam/setStation1AngleX", "Rotation of station 1 around X");
    fStation1AngleYCmd = MakeAngle("/testbeam/setStation1AngleY", "Rotation of station 1 around Y (after X)");
    fStation2AngleXCmd = MakeAngle("/testbeam/setStation2AngleX", "Rotation of station 2 around X");
    fStation2AngleYCmd = MakeAngle("/testbeam/setStation2AngleY", "Rotation of station 2 around Y (after X)");

    fCheckOverlapsCmd = new G4UIcmdWithABool("/testbeam/setCheckOverlaps", this);
    fCheckOverlapsCmd->SetGuidance("Check overlaps when placing the volumes");
    fCheckOverlapsCmd->SetParameterName("check", true);
    fCheckOverlapsCmd->SetDefaultValue(true);
    fCheckOverlapsCmd->AvailableForStates(G4State_PreInit);

    fVerboseCmd = new G4UIcmdWithABool("/testbeam/setVerbose", this);
    fVerboseCmd->SetGuidance("Print every overlap check and the list of crystals");
    fVerboseCmd->SetParameterName("verbose", true);
    fVerboseCmd->SetDefaultValue(true);
    fVerboseCmd->AvailableForStates(G4State_PreInit);

    // ---------------- calorimeter
    fCaloDir = new G4UIdirectory("/testbeam/calo/");
    fCaloDir->SetGuidance("Calorimeter crystals");

    fClearCrystalsCmd = new G4UIcmdWithoutParameter("/testbeam/calo/clearCrystals", this);
    fClearCrystalsCmd->SetGuidance("Remove all calorimeter crystals defined so far");
    fClearCrystalsCmd->AvailableForStates(G4State_PreInit);

    fListCrystalsCmd = new G4UIcmdWithoutParameter("/testbeam/calo/list", this);
    fListCrystalsCmd->SetGuidance("Print the calorimeter crystals");

    fAddCrystalCmd = new G4UIcommand("/testbeam/calo/addCrystal", this);
    fAddCrystalCmd->SetGuidance("Add one crystal (box) to the calorimeter.");
    fAddCrystalCmd->SetGuidance("x, y, z = centre of the crystal in the Geant4 world frame.");
    auto addPar = [&](const char* name, char type, const char* guidance) {
        auto* p = new G4UIparameter(name, type, false);
        p->SetGuidance(guidance);
        fAddCrystalCmd->SetParameter(p);
        return p;
    };
    addPar("matrix", 's', "front or rear")->SetParameterCandidates("front rear");
    addPar("copyNo", 'i', "copy number (e.g. row*ncols + col)");
    addPar("material", 's', "BSO, PWO or NIST name (G4_...)");
    addPar("sizeX", 'd', "section along x");
    addPar("sizeY", 'd', "section along y");
    addPar("length", 'd', "length along z");
    addPar("x", 'd', "x of the centre");
    addPar("y", 'd', "y of the centre");
    addPar("z", 'd', "z of the centre");
    auto* unit = new G4UIparameter("unit", 's', true);
    unit->SetDefaultValue("mm");
    unit->SetParameterCandidates(G4UIcommand::UnitsList(G4UIcommand::CategoryOf("mm")));
    fAddCrystalCmd->SetParameter(unit);
    fAddCrystalCmd->AvailableForStates(G4State_PreInit);

    // geometry commands are needed only by the master thread
    for (G4UIcommand* cmd : std::initializer_list<G4UIcommand*>{
             fIsMicroMegas1Cmd, fMicroMegas1PositionCmd, fPlastic1PositionCmd, fVDet1PositionCmd,
             fIsMicroMegas2Cmd, fMicroMegas2PositionCmd, fPlastic2PositionCmd, fVDet2PositionCmd,
             fBoxPositionCmd, fVDet3PositionCmd,
             fStation1AngleXCmd, fStation1AngleYCmd, fStation2AngleXCmd, fStation2AngleYCmd,
             fCheckOverlapsCmd, fVerboseCmd, fClearCrystalsCmd, fAddCrystalCmd, fListCrystalsCmd}) {
        cmd->SetToBeBroadcasted(false);
    }
}

DetectorConstructionMessenger::~DetectorConstructionMessenger() {
    delete fIsMicroMegas1Cmd;
    delete fMicroMegas1PositionCmd;
    delete fPlastic1PositionCmd;
    delete fVDet1PositionCmd;
    delete fIsMicroMegas2Cmd;
    delete fMicroMegas2PositionCmd;
    delete fPlastic2PositionCmd;
    delete fVDet2PositionCmd;
    delete fBoxPositionCmd;
    delete fVDet3PositionCmd;
    delete fStation1AngleXCmd;
    delete fStation1AngleYCmd;
    delete fStation2AngleXCmd;
    delete fStation2AngleYCmd;
    delete fCheckOverlapsCmd;
    delete fVerboseCmd;
    delete fClearCrystalsCmd;
    delete fAddCrystalCmd;
    delete fListCrystalsCmd;
    delete fCaloDir;
    delete fCmdDir;
}

void DetectorConstructionMessenger::SetNewValue(G4UIcommand *command, G4String newValue) {
    if (command == fIsMicroMegas1Cmd) fDetector->SetIsMicroMegas1(fIsMicroMegas1Cmd->GetNewBoolValue(newValue));
    else if (command == fMicroMegas1PositionCmd) fDetector->SetMicroMegas1Position(fMicroMegas1PositionCmd->GetNewDoubleValue(newValue));
    else if (command == fPlastic1PositionCmd) fDetector->SetPlastic1Position(fPlastic1PositionCmd->GetNewDoubleValue(newValue));
    else if (command == fVDet1PositionCmd) fDetector->SetVDet1Position(fVDet1PositionCmd->GetNewDoubleValue(newValue));
    else if (command == fIsMicroMegas2Cmd) fDetector->SetIsMicroMegas2(fIsMicroMegas2Cmd->GetNewBoolValue(newValue));
    else if (command == fMicroMegas2PositionCmd) fDetector->SetMicroMegas2Position(fMicroMegas2PositionCmd->GetNewDoubleValue(newValue));
    else if (command == fPlastic2PositionCmd) fDetector->SetPlastic2Position(fPlastic2PositionCmd->GetNewDoubleValue(newValue));
    else if (command == fVDet2PositionCmd) fDetector->SetVDet2Position(fVDet2PositionCmd->GetNewDoubleValue(newValue));
    else if (command == fBoxPositionCmd) fDetector->SetBoxPosition(fBoxPositionCmd->GetNewDoubleValue(newValue));
    else if (command == fVDet3PositionCmd) fDetector->SetVDet3Position(fVDet3PositionCmd->GetNewDoubleValue(newValue));
    else if (command == fStation1AngleXCmd) fDetector->SetStation1AngleX(fStation1AngleXCmd->GetNewDoubleValue(newValue));
    else if (command == fStation1AngleYCmd) fDetector->SetStation1AngleY(fStation1AngleYCmd->GetNewDoubleValue(newValue));
    else if (command == fStation2AngleXCmd) fDetector->SetStation2AngleX(fStation2AngleXCmd->GetNewDoubleValue(newValue));
    else if (command == fStation2AngleYCmd) fDetector->SetStation2AngleY(fStation2AngleYCmd->GetNewDoubleValue(newValue));
    else if (command == fVerboseCmd) fDetector->SetVerbose(fVerboseCmd->GetNewBoolValue(newValue));
    else if (command == fCheckOverlapsCmd) fDetector->SetCheckOverlaps(fCheckOverlapsCmd->GetNewBoolValue(newValue));
    else if (command == fClearCrystalsCmd) fDetector->ClearCrystals();
    else if (command == fListCrystalsCmd) fDetector->PrintCrystals();
    else if (command == fAddCrystalCmd) {
        std::istringstream is(newValue);
        CaloCrystal c;
        G4double sx, sy, len, x, y, z;
        G4String unit;
        is >> c.matrix >> c.copyNo >> c.material >> sx >> sy >> len >> x >> y >> z >> unit;
        const G4double u = G4UIcommand::ValueOf(unit);
        c.sizeX = sx * u;
        c.sizeY = sy * u;
        c.length = len * u;
        c.centre = G4ThreeVector(x * u, y * u, z * u);
        fDetector->AddCrystal(c);
    }
}
