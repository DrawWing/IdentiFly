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

#ifndef DWLDAGM_H
#define DWLDAGM_H

#include <QDomDocument>
#include <QImage>

#include "dwRCoordList.h"
#include "dwRclList.h"
#include "dwDataSet.h"

class dwLdaGm
{
public:
    dwLdaGm();
    dwLdaGm(QDomDocument xmlDoc);
    void fromXml(QDomDocument XmlDoc);
    QString getError() const;
    QString getPrototype() const;
    unsigned getReferenceSize() const;
    bool isSane();
    bool hasLda();
    QString classify(dwRCoordList inList);
    int classifyCv(dwData inData);
    QStringList classify(dwRclList & inList);
    QString classifyTab(dwRclList & inList);
    dwDataSet cvaMD(dwRclList & inList);
    dwDataSet cvaProb(dwRclList & inList);
    dwDataSet cvaDistProb(dwRclList & inList);
    dwDataSet cvaScores(dwRclList & inList);
    dwDataSet ldaScores(dwRclList & inList);
    QImage cvaDiagram(dwRclList & inList, unsigned cvX = 1, unsigned cvY = 2);
    dwDataSet confusionMat(dwDataSet inData, int idSize);
    dwDataSet confusionMatLoo(dwDataSet inData, int idSize);

private:
    dwRCoordList reference;
    dwDataSet cf; // LDA classification functions
    QString error;
    dwDataSet cvMeans;
    dwDataSet rawMeans;
    std::vector< dwDataSet > cvCovVec;
    dwDataSet cvCoe;
    dwDataSet cvDist;
    QString prototypeFile;
    std::vector< QString > clasName;
    QStringList renameShort;
    QStringList renameLong;
    double version;

    void extractLdaGmData(QDomElement & ldaGmElement);
    void extractCvaData(QDomElement & cvaElement);
    void extractLdaData(QDomElement & inElement);
    void extractRename(QDomElement & inElement);
    dwDataSet extractMatrix(QDomElement inElement);
    void renameInData();
    double mahDist(dwData inData, dwData inMean, dwDataSet inCov);
    double cdfProb(double inVal) const;
    void reset();
    bool alignToReference(dwRCoordList & inList);
};

#endif // DWLDAGM_H
