import QtQuick 2.15
import "."

// The untried functions alone, straight from the settings: the step "Beta" of the wizard
WizardPage {
    objectName: "betaPage"
    only: "beta"
    firstStart: false // nothing to skip here
}
