##############################################################################
#
#  PROJEKT:   IZL 3 fuer FreeGEOS - English edition
#  DATEI:     izlen.gp  -  Geode-Parameter fuer den GLUE-Linker
#  2026 (c) Johannes Moeller, Syhra - Apache-Lizenz 2.0
#
##############################################################################

name     izlen.app
longname "IZL English"

# eigene Hersteller-ID 16506 (Programm und Icon)
tokenchars "IZLE"
tokenid    16506

type   appl, process, single
class  IzlProcessClass
appobj IzlApp

heapspace 16000
stack     16000

library geos
library ui
library ansic
library math

resource AppResource  ui-object
resource Interface    ui-object
resource IconResource lmem read-only shared
resource TemplateUI   ui-object
resource ProgResource ui-object
resource IzlBackCode  fixed code read-only shared

export IzlTextClass
export IzlFileSelClass
export IzlDialogClass
export IzlNameTextClass
export IzlLogTextClass
