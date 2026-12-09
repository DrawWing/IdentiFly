/*
    Copyright (C) 2026 Adam Tofilski

    This program is free software: you can redistribute it and/or modify
    it under the terms of the GNU General Public License as published by
    the Free Software Foundation, either version 2 of the License, or
    (at your option) any later version.

    This program is distributed in the hope that it will be useful,
    but WITHOUT ANY WARRANTY; without even the implied warranty of
    MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
    GNU General Public License for more details.

    You should have received a copy of the GNU General Public License
    along with this program. If not, see <https://www.gnu.org/licenses/>.
*/

#include "dwAdjust.h"
#include "winginfo.h"

dwAdjust::dwAdjust(dwImage & inImg, const dwImage & master)
    // dwAdjust::dwAdjust(dwImage & inImg, const dwImage & master, int inRadius)
{
    WingInfo masterInfo;
    masterInfo.fromImg(master);
    masterPoints = masterInfo.getLandmarks();

    radius = 20;
    size = 20;
    WingInfo theInfo;
    theInfo.fromImg(inImg);
    thePoints = theInfo.getLandmarks();

    dwRCoordList masterList(masterPoints);
    dwRCoordList theList(thePoints);

    double mcs = masterList.centroidSize();
    double tcs = theList.centroidSize();
    scale = tcs/mcs;

    masterList.scale(1.0/mcs);
    masterList.center();
    theList.scale(1.0/tcs);
    theList.center();
    angle = theList.rotationAngle(masterList);

    scaled = master.scale(scale);
    scaled.mean(4);

    blured = inImg;
    blured.mean(4); //2

    cornerOfset.setXY(-size, -size);
    cornerOfset.rotate(angle);

#ifdef QT_DEBUG
    master.save("D:/wings/_test/debug/master.png");
    scaled.save("D:/wings/_test/debug/scaled.png");
    blured.save("D:/wings/_test/debug/blured.png");
#endif

}

// in order to use inPolint there is need of rescaling
//std::vector< Coord >  dwAdjust::fitLandmarks( std::vector< Coord > & inPoints)
std::vector< realCoord > dwAdjust::adjusted()
{
    std::vector< realCoord > fittedPoints = thePoints;
    for(unsigned i = 0; i < masterPoints.size(); ++i)
    {
        //        realCoord corner(masterPoints[i]);
        //        corner *= scale;
        //        corner += cornerOfset;
        //        masterCut = scaled.crop(corner, 2*size, 2*size, -angle);
        //        meanMaster = masterCut.meanImg();
        //        Coord point = thePoints[i];
        //        //        Coord better = analysePntStep(point);
        //        Coord better = analysePnt(point, 20);
        //        fittedPoints[i] = better;

       fittedPoints[i] = adjustedOne(i);
        // fittedPoints[i] = adjustedFastOne(i);
    }
    return fittedPoints;
}

realCoord dwAdjust::adjustedOne(unsigned nr)
{
    realCoord corner(masterPoints[nr]);
    corner *= scale;
    corner += cornerOfset;
    masterCut = scaled.crop(corner, 2*size, 2*size, -angle);
    meanMaster = masterCut.meanImg();
#ifdef QT_DEBUG
    masterCut.save("D:/wings/_test/debug/masterCut.png");
#endif

    Coord point(thePoints[nr].dx(), thePoints[nr].dy());
    Coord better = analysePnt(point, 20); // difference with adjustedFastOne
    return realCoord(better);
}

realCoord dwAdjust::adjustedFastOne(unsigned nr)
{
    realCoord corner(masterPoints[nr]);
    corner *= scale;
    corner += cornerOfset;
    masterCut = scaled.crop(corner, 2*size, 2*size, -angle);
    meanMaster = masterCut.meanImg();
#ifdef QT_DEBUG
    masterCut.save("D:/wings/_test/debug/masterCut.png");
#endif

    Coord point(thePoints[nr].dx(), thePoints[nr].dy());
    Coord better = analysePntStep(point); // difference with adjustedOne
    return realCoord(better);
}

// finds points with minimum difference
// does not check all pixels in radius (see analysePnt)
Coord dwAdjust::analysePntStep(Coord & thePxl){
    minDiff = 99999999;
    Coord minPxl = thePxl;
    Coord pxl;

    do{
        pxl = minPxl;
        minPxl = findNext(minPxl);
    }while(pxl != minPxl);
    return minPxl;
}

//find if at radius 1 better fit to master image
Coord dwAdjust::findNext(Coord & thePxl){
    Coord minPxl = thePxl;

    for(int i = -1; i < 2; ++i){
        int row = thePxl.dy() + i;
        if(row < 0 || row > blured.height() - 1) continue;
        for(int j = -1; j < 2; ++j){
            int col = thePxl.dx() + j;
            if(col < 0 || col > blured.width() - 1) continue;

            Coord pxl(col, row);
            if(pxl == thePxl) continue;
            int diff = difference(pxl);
            if(diff < minDiff){
                minDiff = diff;
                minPxl = pxl;
            }
        }
    }
    return minPxl;
}

//find if at radius there is better fit to master image
// checks all points in radius
Coord dwAdjust::analysePnt(Coord & thePxl, int radius)
{
    minDiff = 999999999;
    Coord minPxl;

    for(int i = -radius; i < radius + 1; i++){
        int row = thePxl.dy() + i;
        if(row < 0 || row > blured.height() - 1) continue;
        for(int j = -radius; j < radius + 1; j++){
            int col = thePxl.dx() + j;
            if(col < 0 || col > blured.width() - 1) continue;

            Coord pxl(col, row);
            int diff = difference(pxl);
            if(diff < minDiff){
                minDiff = diff;
                minPxl = pxl;
            }
        }
    }
    return minPxl;
}

int dwAdjust::difference(Coord & point)
{
    int x = point.dx() - size;
    int y = point.dy() - size;
//    QImage cropped = blured.copy(x, y, 2*size, 2*size);
//    dwImage test;
//    test = cropped;
    dwImage test = blured.copy(x, y, 2*size, 2*size);

    double testMean = test.meanImg(); //mean image color
    int diff = meanMaster - testMean;
    test.add(diff); //now the two compared images have the same mean
    int imgDiff = test.difference(masterCut);
    return imgDiff;
}

//#ifdef QT_DEBUG
//                tested.save("E:/wings/test/debug/tested.png");
//#endif