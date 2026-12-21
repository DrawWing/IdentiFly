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

#include "dwldagm.h"
#include "dwDataSet.h"
#include "dwChisqr.h"

#include <QGraphicsScene>

#include <algorithm>
#include <cmath>
#include <limits>

#include <opencv2/core/core.hpp>
#include <opencv2/highgui/highgui.hpp>
#include <opencv2/ml/ml.hpp>

using namespace cv;

namespace {
const double kProcrustesWarningThreshold = 100.0;
const double kCvaEllipseChiSquare = 2.4477;
const int kDiagramWidth = 400;
const double kNormalCdfApproxCoeff = 0.626657069;

double eigenvalueAt(const cv::Mat & eigenvalues, int index)
{
    if(eigenvalues.rows == 1)
        return eigenvalues.at< double >(0, index);
    return eigenvalues.at< double >(index, 0);
}

int effectiveEigenvalueDimension(const cv::Mat & eigenvalues)
{
    if(eigenvalues.empty())
        return 0;

    const int eigenvalueCount = eigenvalues.rows == 1
            ? eigenvalues.cols
            : eigenvalues.rows;

    double largestMagnitude = 0.0;
    for(int i = 0; i < eigenvalueCount; ++i)
        largestMagnitude = std::max(largestMagnitude,
                                    std::abs(eigenvalueAt(eigenvalues, i)));

    if(largestMagnitude == 0.0)
        return 0;

    const double tolerance = std::numeric_limits< double >::epsilon()
            * eigenvalueCount
            * largestMagnitude;

    int validDim = 0;
    for(int i = 0; i < eigenvalueCount; ++i)
    {
        const double eigenvalue = eigenvalueAt(eigenvalues, i);
        if(eigenvalue <= tolerance)
            break;
        ++validDim;
    }
    return validDim;
}

}

dwLdaGm::dwLdaGm()
{
    reset();
}

dwLdaGm::dwLdaGm(const QDomDocument & xmlDoc)
{
    fromXml(xmlDoc);
}

void dwLdaGm::fromXml(const QDomDocument & XmlDoc)
{
    reset();

    QString elementName = "identifly";
    QDomElement docElement = XmlDoc.namedItem(elementName).toElement();
    if ( docElement.isNull() )
    {
        error = QObject::tr("No <%1> element found in the XML file!").arg(elementName);
        return;
    }
    QDomElement ldaGmElement;
    QDomElement cvaElement;
    QDomNodeList docElemList = docElement.childNodes();
    for(int i = 0; i < docElemList.size(); ++i)
    {
        QDomNode aNode = docElemList.at(i);
        QDomElement anElement = aNode.toElement();
        if(anElement.isNull())
            continue;
        if(anElement.tagName() == "lda_gm")
        {
            ldaGmElement = anElement;
        }
        else if(anElement.tagName() == "cva")
        {
            cvaElement = anElement;
        }
        else if(anElement.tagName() == "lda")
        {
            extractLdaData(anElement);
        }
        else if(anElement.tagName() == "prototype")
        {
            prototypeFile = anElement.attribute("file").simplified();
        }
        else if(anElement.tagName() == "rename")
        {
            extractRename(anElement);
        }
    }
    if( !ldaGmElement.isNull() )
    {
        extractLdaGmData(ldaGmElement);
    }
    if( !cvaElement.isNull() )
    {
        extractCvaData(cvaElement);
    }

    renameInData();
}

void dwLdaGm::renameInData()
{
    if(renameShort.size() == 0)
        return;

    if(cvMeans.size() != 0)
    {
        cvMeans.rename(renameShort, renameLong);
        clasName = cvMeans.getRowNames();
    }
    for( unsigned i = 0; i < cvCovVec.size(); ++i )
    {
        dwDataSet theDataSet = cvCovVec[i];
        QString theId = theDataSet.getId();
        int index = renameShort.indexOf(theId);
        if( index != -1)
            cvCovVec[i].setId(renameLong[index]);
    }
}

void dwLdaGm::extractLdaGmData(const QDomElement & ldaGmElement)
{
    QDomNodeList ldaElemList = ldaGmElement.childNodes();
    for(int i = 0; i < ldaElemList.size(); ++i){
        QDomNode aNode = ldaElemList.at(i);
        QDomElement anElement = aNode.toElement();
        if(anElement.isNull())
            continue;
        if(anElement.attribute("id") == "reference")
        {
            dwDataSet refData = extractMatrix(anElement);
            if ( (refData.columns() & 1) == 1 )
                error = "Reference data size need to be even number.";
            reference = refData.at(0).toRCoordList();
        }else if(anElement.attribute("id") == "classification_functions")
        {
            cf = extractMatrix(anElement);
        }
    }
}

void dwLdaGm::extractCvaData(const QDomElement & cvaElement)
{
    QDomNodeList cvaElemList = cvaElement.childNodes();
    for(int i = 0; i < cvaElemList.size(); ++i){
        QDomNode aNode = cvaElemList.at(i);
        QDomElement anElement = aNode.toElement();
        if(anElement.isNull())
            continue;
        if(anElement.attribute("id") == "reference")
        {
            dwDataSet refData = extractMatrix(anElement);
            if ( (refData.columns() & 1) == 1 )
                error = "Reference data size need to be even number.";
            reference = refData.at(0).toRCoordList();
        }else if(anElement.attribute("id") == "coefficients")
        {
            cvCoe = extractMatrix(anElement);
        }else if(anElement.attribute("id") == "means")
        {
            cvMeans = extractMatrix(anElement);
            clasName = cvMeans.getRowNames();
        }else if(anElement.tagName() == "covariances")
        {
            QDomNode classNode = anElement.firstChild();
            while(!classNode.isNull()) {
                QDomElement classElement = classNode.toElement();
                if(!classElement.isNull()) {
                    dwDataSet inData;
                    inData.fromXml(classElement);
                    cvCovVec.push_back(inData);
                }
                classNode = classNode.nextSibling();
            }
        }else if(anElement.attribute("id") == "distances")
        {
            cvDist = extractMatrix(anElement);
        }
    }
}
void dwLdaGm::extractLdaData(const QDomElement & inElement)
{
    QDomNodeList cvaElemList = inElement.childNodes();
    for(int i = 0; i < cvaElemList.size(); ++i){
        QDomNode aNode = cvaElemList.at(i);
        QDomElement anElement = aNode.toElement();
        if(anElement.isNull())
            continue;
        if(anElement.attribute("id") == "reference")
        {
            dwDataSet refData = extractMatrix(anElement);
            if ( (refData.columns() & 1) == 1 )
                error = "Reference data size need to be even number.";
            reference = refData.at(0).toRCoordList();
        }else if(anElement.attribute("id") == "coefficients")
        {
            cvCoe = extractMatrix(anElement);
        }else if(anElement.attribute("id") == "means")
        {
            rawMeans = extractMatrix(anElement);
        }else if(anElement.tagName() == "covariances")
        {
            QDomNode classNode = anElement.firstChild();
            while(!classNode.isNull()) {
                QDomElement classElement = classNode.toElement();
                if(!classElement.isNull()) {
                    dwDataSet inData;
                    inData.fromXml(classElement);
                    cvCovVec.push_back(inData);
                }
                classNode = classNode.nextSibling();
            }
        }
    }
    // Convert group means from raw coordinates to CV scores.
    dwRclList rawMeansRcl = rawMeans.toRclList();
    cvMeans = cvaScores(rawMeansRcl);
    clasName = cvMeans.getRowNames();
}

void dwLdaGm::extractRename(const QDomElement & inElement)
{
    QDomNodeList inElemList = inElement.childNodes();
    for(int i = 0; i < inElemList.size(); ++i){
        QDomNode aNode = inElemList.at(i);
        QDomElement anElement = aNode.toElement();
        if(anElement.tagName() == "name")
        {
            QDomNodeList nameNodeList = anElement.childNodes();
            for(int j = 0; j < nameNodeList.size(); ++j){
                QDomNode nameNode = nameNodeList.at(j);
                QDomElement nameElement = nameNode.toElement();
                if(nameElement.tagName() == "short")
                {
                    renameShort.push_back(nameElement.text().simplified());
                }
                else if(nameElement.tagName() == "long")
                {
                    renameLong.push_back(nameElement.text().simplified());
                }
            }
        }
    }
}

dwDataSet dwLdaGm::extractMatrix(const QDomElement & inElement)
{
    dwDataSet outData;
    outData.fromXml(inElement);
    return outData;
}

QString dwLdaGm::getError() const
{
    return error;
}

QString dwLdaGm::getPrototype() const
{
    return prototypeFile;
}

void dwLdaGm::reset()
{
    reference.clear();
    cf = dwDataSet();
    error.clear();
    cvMeans = dwDataSet();
    rawMeans = dwDataSet();
    cvCovVec.clear();
    cvCoe = dwDataSet();
    cvDist = dwDataSet();
    prototypeFile.clear();
    clasName.clear();
    renameShort.clear();
    renameLong.clear();
}

bool dwLdaGm::alignToReference(dwRCoordList & inList)
{
    const unsigned refSize = reference.size();
    if(refSize == 0)
    {
        error = QObject::tr("Reference landmarks are missing.");
        return false;
    }

    if(inList.size() < refSize)
    {
        error = QObject::tr("Number of landmarks smaller than %1.").arg(refSize);
        return false;
    }

    if(!inList.setValidSize(refSize))
    {
        error = QObject::tr("Cannot match input landmarks to reference size %1.").arg(refSize);
        return false;
    }

    if(inList.superimpose(reference) < 0.0)
    {
        error = QObject::tr("Cannot superimpose landmarks on reference.");
        return false;
    }

    return true;
}

unsigned dwLdaGm::getReferenceSize() const
{
    return reference.size();
}

bool dwLdaGm::isSane()
{
    if(!error.isEmpty())
        return false;

    auto failSane = [this](const QString & msg) {
        error = msg;
        return false;
    };

    clasName = cvMeans.getRowNames();
    if(reference.size() == 0)
    {
        return failSane(QObject::tr("Reference landmarks are missing."));
    }

    if(cvMeans.rows() == 0 || cvMeans.columns() == 0)
    {
        return failSane(QObject::tr("CVA means matrix is missing or empty."));
    }

    if(cvCovVec.empty())
    {
        return failSane(QObject::tr("CVA covariance matrices are missing."));
    }

    if(cvCoe.rows() == 0 || cvCoe.columns() == 0)
    {
        return failSane(QObject::tr("CVA coefficients matrix is missing or empty."));
    }

    if(clasName.size() != cvCovVec.size())
    {
        return failSane(QObject::tr("Number of covariance matrices (%1) differs from number of classes (%2).")
                        .arg(cvCovVec.size())
                        .arg(clasName.size()));
    }

    unsigned cvNumber = cvMeans.columns();
    if(cvCoe.rows() != cvNumber)
    {
        return failSane(QObject::tr("Number of canonical variates differs between means (%1) and coefficients (%2).")
                        .arg(cvNumber)
                        .arg(cvCoe.rows()));
    }
    for(unsigned i = 0; i < cvCovVec.size(); ++i)
    {
        if( cvCovVec[i].rows() != cvNumber ||
                cvCovVec[i].columns() != cvNumber )
        {
            return failSane(QObject::tr("Covariance matrix %1 has invalid size (%2 x %3), expected %4 x %4.")
                            .arg(i + 1)
                            .arg(cvCovVec[i].rows())
                            .arg(cvCovVec[i].columns())
                            .arg(cvNumber));
        }
    }
    return true;
}

bool dwLdaGm::hasLda() const
{
    if(cf.size() == 0)
        return false;
    if(reference.size() == 0)
        return false;
    if(cf.columns() != reference.size()+1 )
        return false;
    return true;
}

QString dwLdaGm::classify(dwRCoordList inList)
{
    QString outStr;

    if(cf.rows() == 0)
        return outStr;

    // Validate landmark count.
    unsigned refSize = reference.size();
    if(inList.size() < refSize)
    {
        error = QObject::tr("Number of landmarks smaller than %1.").arg(refSize);
        return outStr;
    }

    inList.setValidSize(refSize);

    // Align input landmarks to reference before scoring.
    double procrustesD = inList.superimpose(reference);
    if (procrustesD > kProcrustesWarningThreshold)
        qDebug() << "Large procrustes distance between reference and input: " << procrustesD;

    const std::vector< realCoord > inCoords = inList.list();
    double maxScore = -999999.9;
    int maxSpecies = 0;
    for(unsigned species = 0; species < cf.rows(); ++species){
        dwData curLst = cf.at(species);
        std::vector< double > curVec = curLst.getData();
        double score = 0;
        unsigned vecI = 0;
        for(unsigned i = 0; i < refSize; ++i){
            score += inCoords.at(i).dx() * curVec.at(vecI);
            ++vecI;
            score += inCoords.at(i).dy() * curVec.at(vecI);
            ++vecI;
        }
        score += curVec.at(vecI);
        if(score > maxScore){
            maxScore = score;
            maxSpecies = species;
        }
    }
    outStr = cf.at(maxSpecies).getId();
    return outStr;
}

// Returns class index or -1 on invalid input.
int dwLdaGm::classifyCv(const dwData & inData)
{
    // Validate landmark count.
    dwData alignedData = inData;
    dwRCoordList inList = alignedData.toRCoordList();
    unsigned refSize = reference.size();
    if(inList.size() < refSize)
    {
        error = QObject::tr("Number of landmarks smaller than %1.").arg(refSize);
        return -1;
    }
    inList.setValidSize(refSize);

    inList.superimpose(reference);
    alignedData.fromRCoordList(inList);

    dwData theMean = cvMeans.at(0);
    dwDataSet theCov = cvCovVec.at(0);
    double minDist = mahDist(alignedData, theMean, theCov);
    int maxSpecies = 0;
    for(unsigned species = 1; species < cvMeans.rows(); ++species){
        theMean = cvMeans.at(species);
        theCov = cvCovVec.at(species);
        double dist = mahDist(alignedData, theMean, theCov);
        if(dist < minDist){
            minDist = dist;
            maxSpecies = species;
        }
    }
    return maxSpecies;
}

QStringList dwLdaGm::classify(const dwRclList & inList)
{
    QStringList outList;

    std::vector< dwRCoordList > inVec = inList.list();
    for( unsigned i = 0; i < inVec.size(); ++i)
    {
        dwRCoordList theList = inVec[i];
        QString theStr = classify(theList);
        outList.push_back(theStr);
    }
    return outList;
}

// Build an HTML table with predicted class per specimen.
QString dwLdaGm::classifyTab(const dwRclList & inList)
{
    QString outTable;
    if(cf.rows() == 0)
        return outTable;
    std::vector< QString >  idList = inList.getIdList();

    QStringList classList;
    std::vector< dwRCoordList > inVec = inList.list();
    for( unsigned i = 0; i < inVec.size(); ++i)
    {
        dwRCoordList theList = inVec[i];
        QString theStr = classify(theList);
        classList.push_back(theStr);
    }

    outTable = "<table border=\"1\" cellpadding=\"1\" cellspacing=\"0\" style=\"border-collapse: collapse\" bordercolor=\"#111111\" width=\"100%\" id=\"AutoNumber1\">\n";

    outTable += "<tr>";
    outTable += "<td align=\"center\">";
    outTable += "id";
    outTable += "</td>";
    outTable += "<td align=\"center\">";
    outTable += "classified as";
    outTable += "</td>";
    outTable += "</tr>\n";

    for (unsigned i = 0; i < idList.size(); ++i)
    {
        outTable += "<tr>";
        outTable += "<td align=\"center\">";
        outTable += idList[i];
        outTable += "</td>";
        outTable += "<td align=\"center\">";
        outTable += classList[i];
        outTable += "</td>";
        outTable += "</tr>\n";
    }

    outTable += "</table>\n";

    return outTable;
}

// Calculate Mahalanobis distances from each specimen to each class mean.
dwDataSet dwLdaGm::cvaMD(const dwRclList & inList)
{
    dwDataSet outDataSet;

    std::vector< QString > outHeader;
    for(unsigned i=0; i<cvCovVec.size(); ++i)
    {
        dwDataSet theDataSet = cvCovVec.at(i);
        QString theString = theDataSet.getId();
        outHeader.push_back(theString);
    }
    outDataSet.setHeader(outHeader);

    std::vector< dwRCoordList > inVec = inList.list();
    for( unsigned i = 0; i < inVec.size(); ++i)
    {
        dwRCoordList theList = inVec[i];
        if(!alignToReference(theList))
            return outDataSet;
        dwData inData;
        inData.fromRCoordList(theList);

        dwData scores = cvCoe.CvaScores(inData);
        Mat scoresMat = scores.toCvMatDouble();
        dwData outData;
        QString theId = theList.getId();
        outData.setId(theId);
        for(unsigned i=0; i<cvCovVec.size(); ++i)
        {
            Mat mean1Mat = cvMeans.at(i).toCvMatDouble();
            Mat covmat = cvCovVec.at(i).toCvMatDouble();

            // Eigenvalue decomposition.
            // PCA of CVA scores
            cv::Mat E, V; // E - eigenvalues, V - coefficients
            cv::eigen(covmat,E,V);
            // Build diagonal covariance in PCA space and drop non-positive eigenvalues.
            int validDim = effectiveEigenvalueDimension(E);
            cv::Mat A = Mat::zeros( validDim, validDim, CV_64FC1);
            for(int i = 0; i < validDim; ++i)
            {
                A.at< double >(i,i) = eigenvalueAt(E, i);
            }
            if(validDim == 0)
            {
                outData.push_back(0.0);
                continue;
            }
            cv::Mat partV(V.t(), cv::Range(0,V.rows), cv::Range(0,validDim));
            cv::Mat theScores = scoresMat * partV;
            cv::Mat theMean = mean1Mat * partV;
            cv::Mat theIcovar;
            invert(A, theIcovar, DECOMP_SVD);
            double theDist = Mahalanobis(theScores, theMean, theIcovar);
            outData.push_back(theDist);
        }
        outDataSet.push_back(outData);
    }
    return outDataSet;
}

dwDataSet dwLdaGm::cvaProb(const dwRclList & inList)
{
    dwDataSet outDataSet;

    std::vector< QString > outHeader;
    for(unsigned i=0; i<cvCovVec.size(); ++i)
    {
        dwDataSet theDataSet = cvCovVec.at(i);
        QString theString = theDataSet.getId();
        outHeader.push_back(theString);
    }
    outDataSet.setHeader(outHeader);

    std::vector< dwRCoordList > inVec = inList.list();
    for( unsigned i = 0; i < inVec.size(); ++i)
    {
        dwRCoordList theList = inVec[i];
        if(!alignToReference(theList))
            return outDataSet;
        dwData inData;
        inData.fromRCoordList(theList);
        dwData scores = cvCoe.CvaScores(inData);
        Mat scoresMat = scores.toCvMatDouble();
        dwData outData;
        QString theId = theList.getId();
        outData.setId(theId);
        for(unsigned i=0; i<cvCovVec.size(); ++i)
        {
            Mat mean1Mat = cvMeans.at(i).toCvMatDouble();
            Mat covmat = cvCovVec.at(i).toCvMatDouble();

            // Eigenvalue decomposition.
            // PCA of CVA scores
            cv::Mat E, V; // E - eigenvalues, V - coefficients
            cv::eigen(covmat,E,V);
            // Remove PCs with non-positive eigenvalues.
            int validDim = effectiveEigenvalueDimension(E);
            cv::Mat A = Mat::zeros( validDim, validDim, CV_64FC1);
            for(int i = 0; i < validDim; ++i)
            {
                A.at< double >(i,i) = eigenvalueAt(E, i);
            }
            if(validDim == 0)
            {
                outData.push_back(0.0);
                continue;
            }
            cv::Mat partV(V.t(), cv::Range(0,V.rows), cv::Range(0,validDim));
            cv::Mat theScores = scoresMat * partV;
            cv::Mat theMean = mean1Mat * partV;
            cv::Mat theIcovar;
            dwChisqr chi;
            double probability = 0.0;
            if(validDim > 0)
            {
                invert(A, theIcovar, DECOMP_SVD);
                double theDist = Mahalanobis(theScores, theMean, theIcovar);
                if(std::isfinite(theDist))
                    probability = chi.probability(validDim, theDist*theDist);
            }

            outData.push_back(probability);
        }
        outDataSet.push_back(outData);
    }
    return outDataSet;
}

dwDataSet dwLdaGm::cvaDistProb(const dwRclList & inList)
{
    dwDataSet outDataSet;
    if(cvDist.rows() < cvMeans.rows() || cvDist.columns() < 2)
    {
        error = QObject::tr("CVA distance statistics are missing or incomplete.");
        return outDataSet;
    }

    std::vector< QString > outHeader;
    for(unsigned i=0; i<cvCovVec.size(); ++i)
    {
        dwDataSet theDataSet = cvCovVec.at(i);
        QString theString = theDataSet.getId();
        outHeader.push_back(theString);
    }
    outDataSet.setHeader(outHeader);

    std::vector< dwRCoordList > inVec = inList.list();
    for( unsigned i = 0; i < inVec.size(); ++i)
    {
        dwRCoordList theList = inVec[i];
        if(!alignToReference(theList))
            return outDataSet;
        dwData inData;
        inData.fromRCoordList(theList);

        dwData scores = cvCoe.CvaScores(inData);

        dwData outData;
        QString theId = theList.getId();
        outData.setId(theId);
        for(unsigned i=0; i < cvMeans.size(); ++i)
        {
            dwData theMean = cvMeans.at(i);
            dwData distData = cvDist.at(i);
            double eDist = scores.eDistance(theMean);
            double z = (distData.at(0)-eDist)/distData.at(1); // (dist - meanDist) / sd
            double probability = cdfProb(z);
            if(distData.at(0) < eDist)
                probability = 1.0-probability;
            outData.push_back(probability);
        }
        outDataSet.push_back(outData);
    }
    return outDataSet;
}

dwDataSet dwLdaGm::cvaScores(const dwRclList & inList)
{
    dwDataSet outDataSet;

    std::vector< QString > outHeader;
    for(unsigned i=0; i < cvCoe.rows(); ++i)
    {
        dwData theData = cvCoe.at(i);
        QString theString = theData.getId();
        outHeader.push_back(theString);
    }
    outDataSet.setHeader(outHeader);

    std::vector< dwRCoordList > inVec = inList.list();
    for( unsigned i = 0; i < inVec.size(); ++i)
    {
        dwRCoordList theList = inVec[i];
        if(!alignToReference(theList))
            return outDataSet;
        dwData inData;
        inData.fromRCoordList(theList);

        dwData scores = cvCoe.CvaScores(inData);
        outDataSet.push_back(scores);
    }
    return outDataSet;
}

dwDataSet dwLdaGm::ldaScores(const dwRclList & inList)
{
    dwDataSet outDataSet;

    std::vector< QString > outHeader;
    for(unsigned i=0; i < cf.rows(); ++i)
    {
        dwData theData = cf.at(i);
        QString theString = theData.getId();
        outHeader.push_back(theString);
    }
    outDataSet.setHeader(outHeader);

    std::vector< dwRCoordList > inVec = inList.list();
    for( unsigned i = 0; i < inVec.size(); ++i)
    {
        dwRCoordList theList = inVec[i];
        if(!alignToReference(theList))
            return outDataSet;
        dwData inData;
        inData.fromRCoordList(theList);

        dwData scores = cf.CvaScores(inData);
        outDataSet.push_back(scores);
    }
    return outDataSet;
}

// cvX/cvY are 1-based CV indices used for X and Y axes.
QImage dwLdaGm::cvaDiagram(const dwRclList & inList,  unsigned cvX, unsigned cvY)
{
    if(cvCovVec.empty() || cvMeans.rows() == 0)
    {
        error = QObject::tr("CVA diagram requires class means and covariance matrices.");
        return QImage();
    }
    if(cvCovVec.size() < static_cast<unsigned>(cvMeans.rows()))
    {
        error = QObject::tr("Number of covariance matrices is smaller than number of classes.");
        return QImage();
    }

    // All covariance matrices are expected to have the same size.
    unsigned maxSize = cvCovVec.at(0).size();
    if(cvX == cvY || cvX > maxSize || cvY > maxSize)
        return QImage();

    --cvX;
    --cvY;

    QGraphicsScene scene;
    QPen pen;
    pen.setWidth(1);
    pen.setCosmetic(true);
    pen.setColor(Qt::black);
    QBrush brush(Qt::black);

    std::vector< QColor > color;
    color.push_back(Qt::black);
    color.push_back(Qt::blue);
    color.push_back(Qt::red);
    color.push_back(Qt::green);
    color.push_back(Qt::darkRed);
    color.push_back(Qt::darkGreen);
    color.push_back(Qt::darkBlue);
    color.push_back(Qt::cyan);
    color.push_back(Qt::darkCyan);
    color.push_back(Qt::magenta);
    color.push_back(Qt::darkMagenta);
    color.push_back(Qt::yellow);
    color.push_back(Qt::darkYellow);
    color.push_back(Qt::gray);
    color.push_back(Qt::darkGray);
    color.push_back(Qt::lightGray);

    // Calculate ellipse sizes from class covariance matrices.
    Mat meansMat = cvMeans.toCvMatDouble();
    int cvSize = meansMat.rows;
    std::vector< double > halfmajoraxis(cvSize, 0.0);
    std::vector< double > halfminoraxis(cvSize, 0.0);
    std::vector< QPointF > mean(cvSize);

    for(int i=0; i<cvSize; ++i)
    {
        cv::Mat covmat(2,2,CV_64FC1); // 2x2 covariance for displayed CV axes
        dwDataSet covDataSet = cvCovVec.at(i);
        covmat.at< double >(0,0) = covDataSet.valueXY(cvX,cvX);
        covmat.at< double >(0,1) = covDataSet.valueXY(cvX,cvY);
        covmat.at< double >(1,0) = covDataSet.valueXY(cvY,cvX);
        covmat.at< double >(1,1) = covDataSet.valueXY(cvY,cvY);

        QPointF theMean( meansMat.at < double >(i,cvX) , meansMat.at < double >(i,cvY));
        mean[i] = theMean;
        // Get eigenvalues and eigenvectors.
        cv::Mat eigenvalues, eigenvectors;
        cv::eigen(covmat, eigenvalues, eigenvectors);

        // Angle between the largest eigenvector and x-axis.
        double angleRad = atan2(eigenvectors.at<double>(0,cvY), eigenvectors.at<double>(0,cvX));

        // Convert radians to degrees.
        double angle = 180.0*angleRad/3.14159265359;

        // Calculate minor/major axis lengths.
        double chisquare_val = kCvaEllipseChiSquare;
        halfmajoraxis[i]=chisquare_val*sqrt(eigenvalues.at<double>(0));
        halfminoraxis[i]=chisquare_val*sqrt(eigenvalues.at<double>(1));

        pen.setColor(color[i % 15]);
        QPointF topLeft(-halfmajoraxis[i], halfminoraxis[i]);
        QPointF bottomRight(halfmajoraxis[i], -halfminoraxis[i]);
        QRectF rect(topLeft, bottomRight);
        QGraphicsEllipseItem * ellipseItem = scene.addEllipse(rect, pen);
        ellipseItem->setRotation(angle);
        ellipseItem->setPos(mean[i]);
    }

    // Get bounding range of ellipses.
    double minX = mean[0].x() - halfmajoraxis[0];
    double maxX = mean[0].x() + halfmajoraxis[0];
    double minY = mean[0].y() - halfmajoraxis[0];
    double maxY = mean[0].y() + halfmajoraxis[0];
    for(int i=1; i<cvSize; ++i)
    {
        double extremum = mean[i].x() - halfmajoraxis[i];
        if( extremum < minX)
            minX = extremum;
        extremum = mean[i].x() + halfmajoraxis[i];
        if( extremum > maxX)
            maxX = extremum;
        extremum = mean[i].y() - halfmajoraxis[i];
        if( extremum < minY)
            minY = extremum;
        extremum = mean[i].y() + halfmajoraxis[i];
        if( extremum > maxY)
            maxY = extremum;
    }
    double frameMargin = 0.05*(maxX - minX);
    minX-=frameMargin;
    maxX+=frameMargin;
    minY-=frameMargin;
    maxY+=frameMargin;
    double sizeX = maxX - minX;
    double sizeY = maxY - minY;
    double sizeMax;
    if(sizeX>sizeY)
        sizeMax = sizeX;
    else
        sizeMax = sizeY;
    if(sizeMax <= 0.0)
    {
        error = QObject::tr("CVA diagram range is empty.");
        return QImage();
    }

    double tickSize = 0.0125*sizeMax;
    double tickDistance = sizeMax/10.0;
    double theFactor;
    for(double factor = 0.0001; factor<1000; factor*=10)
    {
        theFactor = factor;
        if(theFactor>tickDistance)
            break;
        theFactor = factor*2.0;
        if(theFactor>tickDistance)
            break;
        theFactor = factor*5.0;
        if(theFactor>tickDistance)
            break;
    }
    int precision = 0;
    if(theFactor > 1.0)
        precision = 0;
    else
        precision = -log(theFactor)-1;

    double txtScale = 0.0025*sizeMax;
    QTransform txtTransform(txtScale, 0.0, 0.0, 0.0, -txtScale, 0.0, 0.0, 0.0, 1.0);

    pen.setColor(Qt::black);

    if( minX<0.0 && maxX>0.0 )
    {
        double nextTick=0.0;
        while(nextTick<maxX)
        {
            QString tickNum;
            tickNum.setNum(nextTick,'f',precision);
            QGraphicsSimpleTextItem * textItem = scene.addSimpleText(tickNum);
            textItem->setPos(nextTick, minY+6*tickSize);
            textItem->setBrush(brush);
            textItem->setTransform(txtTransform);

            QLineF line(QPointF(nextTick,minY), QPointF(nextTick,minY+tickSize));
            scene.addLine(line, pen);
            QLineF line1(QPointF(nextTick,maxY), QPointF(nextTick,maxY-tickSize));
            scene.addLine(line1, pen);
            nextTick+=theFactor;
        }
        nextTick=0.0;
        nextTick-=theFactor;
        while(nextTick>minX)
        {
            QString tickNum;
            tickNum.setNum(nextTick,'f',precision);
            QGraphicsSimpleTextItem * textItem = scene.addSimpleText(tickNum);
            textItem->setPos(nextTick, minY+6*tickSize);
            textItem->setBrush(brush);
            textItem->setTransform(txtTransform);

            QLineF line(QPointF(nextTick,minY), QPointF(nextTick,minY+tickSize));
            scene.addLine(line, pen);
            QLineF line1(QPointF(nextTick,maxY), QPointF(nextTick,maxY-tickSize));
            scene.addLine(line1, pen);
            nextTick-=theFactor;
        }
    }else
    {
        double nextTick = floor(minX*theFactor);
        while(nextTick < minX)
            nextTick+=theFactor;
        while(nextTick<maxX)
        {
            QString tickNum;
            tickNum.setNum(nextTick,'f',precision);
            QGraphicsSimpleTextItem * textItem = scene.addSimpleText(tickNum);
            textItem->setPos(nextTick, minY+6*tickSize);
            textItem->setBrush(brush);
            textItem->setTransform(txtTransform);

            QLineF line(QPointF(nextTick,minY), QPointF(nextTick,minY+tickSize));
            scene.addLine(line, pen);
            QLineF line1(QPointF(nextTick,maxY), QPointF(nextTick,maxY-tickSize));
            scene.addLine(line1, pen);
            nextTick+=theFactor;
        }
    }

    if( minY<0.0 && maxY>0.0 )
    {
        double nextTick=0.0;
        while(nextTick<maxY)
        {
            QString tickNum;
            tickNum.setNum(nextTick,'f',precision);
            QGraphicsSimpleTextItem * textItem = scene.addSimpleText(tickNum);
            textItem->setPos(minX+2*tickSize, nextTick);
            textItem->setBrush(brush);
            textItem->setTransform(txtTransform);

            QLineF line(QPointF(minX, nextTick), QPointF(minX+tickSize, nextTick));
            scene.addLine(line, pen);
            QLineF line1(QPointF(maxX, nextTick), QPointF(maxX-tickSize, nextTick));
            scene.addLine(line1, pen);
            nextTick+=theFactor;
        }
        nextTick=0.0;
        nextTick-=theFactor;
        while(nextTick>minY)
        {
            QString tickNum;
            tickNum.setNum(nextTick,'f',precision);
            QGraphicsSimpleTextItem * textItem = scene.addSimpleText(tickNum);
            textItem->setPos(minX+2*tickSize, nextTick);
            textItem->setBrush(brush);
            textItem->setTransform(txtTransform);

            QLineF line(QPointF(minX, nextTick), QPointF(minX+tickSize, nextTick));
            scene.addLine(line, pen);
            QLineF line1(QPointF(maxX, nextTick), QPointF(maxX-tickSize, nextTick));
            scene.addLine(line1, pen);
            nextTick-=theFactor;
        }
    }else
    {
        double nextTick = floor(minY*theFactor);
        while(nextTick < minY)
            nextTick+=theFactor;
        while(nextTick<maxY)
        {
            QString tickNum;
            tickNum.setNum(nextTick,'f',precision);
            QGraphicsSimpleTextItem * textItem = scene.addSimpleText(tickNum);
            textItem->setPos(minX+2*tickSize, nextTick);
            textItem->setBrush(brush);
            textItem->setTransform(txtTransform);

            QLineF line(QPointF(minX, nextTick), QPointF(minX+tickSize, nextTick));
            scene.addLine(line, pen);
            QLineF line1(QPointF(maxX, nextTick), QPointF(maxX-tickSize, nextTick));
            scene.addLine(line1, pen);
            nextTick+=theFactor;
        }
    }

    // Ellipse labels.
    for(int i=0; i<cvSize; ++i)
    {
        QGraphicsSimpleTextItem * textItem = scene.addSimpleText(cvMeans.at(i).getId());
        QBrush ellipseBrush(color[i % 15]);
        textItem->setBrush(ellipseBrush);
        textItem->setTransform(txtTransform);

        QRectF bound = textItem-> boundingRect();
        textItem->setPos(mean[i].x()-bound.width()*txtScale/2.0, mean[i].y()+bound.height()*txtScale/2.0);
    }

    // Specimen points.
    std::vector< dwRCoordList > inVec = inList.list();
    for( unsigned i = 0; i < inVec.size(); ++i)
    {
        dwRCoordList theList = inVec[i];
        if(!alignToReference(theList))
            return QImage();
        dwData inData;
        inData.fromRCoordList(theList);

        // Paint specimen points.
        dwData scores = cvCoe.CvaScores(inData);
        double markerSize = 0.005*sizeMax;
        if(scores.size() > cvY)
        {
            QRectF marker(QPointF(-markerSize,-markerSize), QPointF(markerSize,markerSize));
            QGraphicsRectItem * markerItem = scene.addRect(marker, pen, brush);
            markerItem->setPos(scores.at(cvX), scores.at(cvY));
        }
    }
    QRectF sceneFrame(QPointF(minX, minY), QPointF(maxX, maxY));
    scene.addRect(sceneFrame, pen);
    int wdh = kDiagramWidth;
    int hgt = wdh*(maxY-minY)/(maxX-minX);
    QRectF target(QPointF(0, 0), QPointF(wdh, hgt));

    QImage img(wdh, hgt, QImage::Format_ARGB32_Premultiplied);
    QPainter painter(&img);
    painter.setRenderHint(QPainter::Antialiasing, true);
    scene.render(&painter, target, sceneFrame);

    return img.mirrored();
}
dwDataSet dwLdaGm::confusionMat(const dwDataSet & inData, int idSize)
{
    std::vector< std::vector< int > > outTab;
    for(unsigned i = 0; i < clasName.size(); ++i)
    {
        std::vector< int > outRow(clasName.size(),0);
        outTab.push_back(outRow);
    }

    for(unsigned i = 0; i < inData.rows(); ++i)
    {
        dwData theRow = inData.at(i);
        QString inClas = theRow.getId();
        inClas.truncate(idSize);

        int inClasIndex = -1;
        for(unsigned j = 0; j < clasName.size(); ++j)
        {
            if(clasName[j]==inClas)
            {
                inClasIndex = j;
                break;
            }
        }
        if(inClasIndex == -1)
            continue;
        int theClas = classifyCv(theRow);
        if(theClas >= 0 && (unsigned)theClas < clasName.size())
            ++outTab[inClasIndex][theClas];
    }

    std::vector< QString > outHeader = clasName;
    outHeader.push_back("total");
    outHeader.push_back("correct");

    dwDataSet outData;
    outData.setHeader(outHeader);

    std::vector< int > colTotal(clasName.size(),0);
    int total = 0;
    int correct = 0;
    for(unsigned i = 0; i < clasName.size(); ++i)
    {
        dwData outRow;
        outRow.setId(clasName[i]);
        int rowTotal = 0;
        for(unsigned j = 0; j < clasName.size(); ++j)
        {
            outRow.push_back(outTab[i][j]);
            rowTotal += outTab[i][j];
            colTotal[j] += outTab[i][j];
            total += outTab[i][j];
        }
        outRow.push_back(rowTotal);
        correct += outTab[i][i];
        double rowCorrect = outTab[i][i]/(double)rowTotal;
        outRow.push_back(rowCorrect);
        outData.push_back(outRow);
    }
    dwData outRow;
    outRow.setId("total");
    for(unsigned j = 0; j < clasName.size(); ++j)
    {
        outRow.push_back(colTotal[j]);
    }
    outRow.push_back(total);
    double rowCorrect = (double)correct/(double)total;
    outRow.push_back(rowCorrect);
    outData.push_back(outRow);
    return outData;
}

dwDataSet dwLdaGm::confusionMatLoo(const dwDataSet & inData, int idSize)
{
    dwLdaGm original = *this;
    const std::vector< QString > &originalClasName = original.clasName;

    std::vector< std::vector< int > > outTab;
    for(unsigned i = 0; i < originalClasName.size(); ++i)
    {
        std::vector< int > outRow(originalClasName.size(),0);
        outTab.push_back(outRow);
    }

    for(unsigned i = 0; i < inData.rows(); ++i)
    {
        dwDataSet theData = inData;
        dwData theRow = theData.removeRow(i);
        QString dwXmlTxt = theData.getDwXml(idSize);
        QDomDocument XmlDoc;
        XmlDoc.setContent(dwXmlTxt);
        fromXml(XmlDoc);

        QString inClas = theRow.getId();
        inClas.truncate(idSize);

        int inClasIndex = -1;
        for(unsigned j = 0; j < originalClasName.size(); ++j)
        {
            if(originalClasName[j]==inClas)
            {
                inClasIndex = j;
                break;
            }
        }
        if(inClasIndex == -1)
            continue;
        int theClas = classifyCv(theRow);
        if(theClas >= 0 && (unsigned)theClas < originalClasName.size())
            ++outTab[inClasIndex][theClas];
    }

    std::vector< QString > outHeader = originalClasName;
    outHeader.push_back("total");
    outHeader.push_back("correct");

    dwDataSet outData;
    outData.setHeader(outHeader);

    std::vector< int > colTotal(originalClasName.size(),0);
    int total = 0;
    int correct = 0;
    for(unsigned i = 0; i < originalClasName.size(); ++i)
    {
        dwData outRow;
        outRow.setId(originalClasName[i]);
        int rowTotal = 0;
        for(unsigned j = 0; j < originalClasName.size(); ++j)
        {
            outRow.push_back(outTab[i][j]);
            rowTotal += outTab[i][j];
            colTotal[j] += outTab[i][j];
            total += outTab[i][j];
        }
        outRow.push_back(rowTotal);
        correct += outTab[i][i];
        double rowCorrect = outTab[i][i]/(double)rowTotal;
        outRow.push_back(rowCorrect);
        outData.push_back(outRow);
    }
    dwData outRow;
    outRow.setId("total");
    for(unsigned j = 0; j < originalClasName.size(); ++j)
    {
        outRow.push_back(colTotal[j]);
    }
    outRow.push_back(total);
    double rowCorrect = (double)correct/(double)total;
    outRow.push_back(rowCorrect);
    outData.push_back(outRow);

    *this = original;
    return outData;
}

// Calculate Mahalanobis distance between specimen and class mean.
double dwLdaGm::mahDist(const dwData & inData, const dwData & inMean, const dwDataSet & inCov)
{
    dwData alignedData = inData;
    dwData scores = cvCoe.CvaScores(alignedData);
    Mat scoresMat = scores.toCvMatDouble();

    Mat meanMat = inMean.toCvMatDouble();
    Mat covmat = inCov.toCvMatDouble();

    // Eigenvalue decomposition.
    // PCA of CVA scores
    cv::Mat E, V; // E - eigenvalues, V - coefficients
    cv::eigen(covmat,E,V);
    // Build diagonal covariance in PCA space and drop non-positive eigenvalues.
    int validDim = effectiveEigenvalueDimension(E);
    cv::Mat A = Mat::zeros( validDim, validDim, CV_64FC1);
    for(int i = 0; i < validDim; ++i)
    {
        A.at< double >(i,i) = eigenvalueAt(E, i);
    }
    if(validDim == 0)
        return 0.0;
    cv::Mat partV(V.t(), cv::Range(0,V.rows), cv::Range(0,validDim));
    cv::Mat theScores = scoresMat * partV;
    cv::Mat theMean = meanMat * partV;
    cv::Mat theIcovar;
    invert(A, theIcovar, DECOMP_SVD);
    double theDist = Mahalanobis(theScores, theMean, theIcovar);

    return theDist;
}

// Fast approximation of the standard normal CDF.
double dwLdaGm::cdfProb(double inVal) const
{
    if(std::isnan(inVal))
        return 0.5;

    if(inVal == std::numeric_limits<double>::infinity())
        return 1.0;
    if(inVal == -std::numeric_limits<double>::infinity())
        return 0.0;

    const double absoluteVal = std::abs(inVal);
    const double positiveProb =
            0.5*(1.0+sqrt(1.0-exp(-kNormalCdfApproxCoeff*absoluteVal*absoluteVal)));
    return inVal < 0.0 ? 1.0-positiveProb : positiveProb;
}