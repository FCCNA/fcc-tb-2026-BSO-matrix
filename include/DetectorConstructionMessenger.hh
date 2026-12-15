//
// Created by dboccanfuso on 3/4/26.
//

#ifndef TBMICROMEGAS_DETECTORCONSTRUCTIONMESSENGER_HH
#define TBMICROMEGAS_DETECTORCONSTRUCTIONMESSENGER_HH

#include "G4UImessenger.hh"
#include "globals.hh"

class DetectorConstruction;
class G4UIdirectory;
class G4UIcommand;
class G4UIcmdWithADoubleAndUnit;
class G4UIcmdWithABool;
class G4UIcmdWithoutParameter;

/// UI commands to configure the geometry (all before /run/initialize):
///   /testbeam/setMicroMegas1|2 <bool>                  station present
///   /testbeam/set{MicroMegas,Plastic,VirtualDetector}{1,2}Position <z> <unit>
///   /testbeam/setBoxPosition <z> <unit>
///   /testbeam/setVirtualDetector3Position <z> <unit>
///   /testbeam/setStation{1,2}Angle{X,Y} <angle> <unit>
///   /testbeam/setCheckOverlaps <bool>
///   /testbeam/setVerbose <bool>                        print every overlap check and crystal
///   /testbeam/calo/clearCrystals
///   /testbeam/calo/addCrystal <front|rear> <copyNo> <material> <sizeX> <sizeY> <length> <x> <y> <z> <unit>
///        (x, y, z = centre of the crystal in the Geant4 world frame)
///   /testbeam/calo/list
/// The commands are not broadcast to the worker threads (the geometry is built
/// by the master), so they are not echoed again by every thread.

class DetectorConstructionMessenger: public G4UImessenger
{
public:
    DetectorConstructionMessenger(DetectorConstruction* mydet);
    ~DetectorConstructionMessenger() override;

    void SetNewValue(G4UIcommand* command, G4String newValues) override;

private:
    G4UIcmdWithADoubleAndUnit* MakeLength(const G4String& name, const G4String& guidance, G4double defaultCm);
    G4UIcmdWithADoubleAndUnit* MakeAngle(const G4String& name, const G4String& guidance);

    DetectorConstruction* fDetector{nullptr};

    G4UIdirectory* fCmdDir{nullptr};
    G4UIdirectory* fCaloDir{nullptr};

    // station 1
    G4UIcmdWithABool* fIsMicroMegas1Cmd{nullptr};
    G4UIcmdWithADoubleAndUnit* fMicroMegas1PositionCmd{nullptr};
    G4UIcmdWithADoubleAndUnit* fPlastic1PositionCmd{nullptr};
    G4UIcmdWithADoubleAndUnit* fVDet1PositionCmd{nullptr};
    // station 2
    G4UIcmdWithABool* fIsMicroMegas2Cmd{nullptr};
    G4UIcmdWithADoubleAndUnit* fMicroMegas2PositionCmd{nullptr};
    G4UIcmdWithADoubleAndUnit* fPlastic2PositionCmd{nullptr};
    G4UIcmdWithADoubleAndUnit* fVDet2PositionCmd{nullptr};
    // box, last vdet
    G4UIcmdWithADoubleAndUnit* fBoxPositionCmd{nullptr};
    G4UIcmdWithADoubleAndUnit* fVDet3PositionCmd{nullptr};
    // rotations
    G4UIcmdWithADoubleAndUnit* fStation1AngleXCmd{nullptr};
    G4UIcmdWithADoubleAndUnit* fStation1AngleYCmd{nullptr};
    G4UIcmdWithADoubleAndUnit* fStation2AngleXCmd{nullptr};
    G4UIcmdWithADoubleAndUnit* fStation2AngleYCmd{nullptr};

    G4UIcmdWithABool* fCheckOverlapsCmd{nullptr};
    G4UIcmdWithABool* fVerboseCmd{nullptr};

    // calorimeter
    G4UIcmdWithoutParameter* fClearCrystalsCmd{nullptr};
    G4UIcommand* fAddCrystalCmd{nullptr};
    G4UIcmdWithoutParameter* fListCrystalsCmd{nullptr};
};

#endif //TBMICROMEGAS_DETECTORCONSTRUCTIONMESSENGER_HH
