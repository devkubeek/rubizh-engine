#pragma once

// UA build: the world of the video report of a strike, see GameClient/UAReport.h

class RTS3DScene;

void uaReportViewInit();
void uaReportViewOver();
void uaReportView( RTS3DScene *scene, float water );	///< once a picture, before the world itself; water: the height of the river, below -1000 = none
