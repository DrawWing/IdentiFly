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

#include <QFile>
#include <QTextStream>

#include "dwRclList.h"
#include "dwImg.h"
#include "winginfo.h"

dwRclList::dwRclList(void)
{
	id = "";
	minRcListSize = 0;
	maxRcListSize = 0;
}

dwRCoordList dwRclList::at(unsigned i)
{
    return rclList.at(i);
}

void dwRclList::push_back(const dwRCoordList & rcl)
{
	int size = rcl.size();
	if(size == 0)
		return;
	rclList.push_back(rcl);

	if(minRcListSize == 0){
		minRcListSize = size;
		maxRcListSize = size;
		return;
	}
	if(size < minRcListSize)
		minRcListSize = size;
	if(size > maxRcListSize)
		maxRcListSize = size;
}

QString dwRclList::readTps(const QString & resources)
{
    QString error;

    rclList.clear();
    minRcListSize = 0;
    maxRcListSize = 0;

    QFile in_file(resources);
    if (!in_file.open(QIODevice::ReadOnly | QIODevice::Text))
        return QString("Unable to open TPS file: %1").arg(resources);

    int lineCount = 0;
    QTextStream in(&in_file);
    id = resources;

    dwRCoordList rcl;
    int lm = 0;
    QString image = "";
    QString id = "";

    while (!in.atEnd())
    {
        QString ln = in.readLine();
        ln = ln.simplified();
        ++lineCount;
        if( (ln.startsWith("LM=")) || (ln.startsWith("lm=")) )
        {
            if(rcl.size() > 0) // not first configuration
            {
                if(rcl.size() > 0 && lm != (int) rcl.size())
                    error += QString("No match between LM and landmarks number before line %1.\n").arg(lineCount);
                if(rcl.size() > 0) {
                    if(!image.isEmpty())
                        rcl.setId(image);
                    else if(!id.isEmpty())
                        rcl.setId(id);
                    rclList.push_back(rcl);
                }

                rcl.clear();
                lm = 0;
                image.clear();
                id.clear();
            }
            ln.remove(0,3); //first 3 characters
            bool ok;
            lm = ln.toInt(&ok);
            if(!ok)
                error += QString("Incorrect LM argument in line %1.\n").arg(lineCount);
        }
        else if( !ln.isEmpty() &&
                 (ln[0].isDigit() || ln[0] == '-' || ln[0] == '+' || ln[0] == '.') ) // coordinates
        {
            if(ln.contains(","))
                ln.replace(",",".");

            QStringList coordList = ln.split(" ", Qt::SkipEmptyParts, Qt::CaseInsensitive);
            if(coordList.size() > 2) {
                error += QString("Too many coordinates in line %1.\n").arg(lineCount);
            }
            if(coordList.size() < 2) {
                error += QString("Error reading coordinates in line %1.\n").arg(lineCount);
                continue;
            }

            bool ok;
            double x = coordList[0].toDouble(&ok);
            if(!ok) {
                error += QString("Error reading coordinates in line %1.\n").arg(lineCount);
                continue;
            }

            double y = coordList[1].toDouble(&ok);
            if(!ok) {
                error += QString("Error reading coordinates in line %1.\n").arg(lineCount);
                continue;
            }

            realCoord pxl(x,y);
            rcl.push_back(pxl);
        }
        else if( (ln.startsWith("COMMENT=")) || (ln.startsWith("comment=")) )
            continue;
        else if( (ln.startsWith("IMAGE=")) || (ln.startsWith("image=")) )
        {
            ln.remove(0,6); //first 6 characters
            image = ln;
        }
        else if( (ln.startsWith("ID=")) || (ln.startsWith("id=")) )
        {
            ln.remove(0,3); //first 3 characters
            id = ln;
        }
    }
    if(rcl.size() > 0 && lm != (int) rcl.size())
        error += QString("No match between LM and landmarks number before line %1.\n").arg(lineCount);
    if(rcl.size() > 0) {
        if(!image.isEmpty())
            rcl.setId(image);
        else if(!id.isEmpty())
            rcl.setId(id);
        rclList.push_back(rcl);
    }

    for(unsigned i = 0; i < rclList.size(); ++i){
        int size = rclList[i].size();
        if(size > maxRcListSize)
            maxRcListSize = size;
    }
    minRcListSize = maxRcListSize;
    for(unsigned i = 0; i < rclList.size(); ++i){
        int size = rclList[i].size();
        if(size < minRcListSize)
            minRcListSize = size;
    }

    return error;
}

QString dwRclList::readCsv(const QString & resources)
{
    rclList.clear();
    minRcListSize = 0;
    maxRcListSize = 0;

    QFile in_file(resources);
    if (!in_file.open(QIODevice::ReadOnly | QIODevice::Text))
        return QString("Unable to open CSV file: %1").arg(resources);

    QTextStream in(&in_file);
    id = resources;

    if(in.atEnd())
        return QString();

    QString header = in.readLine();
    int lineCount = 1;
    QString error;
    QChar separator;
    if(header.contains(';'))
        separator = ';';
    else if(header.contains(','))
        separator = ',';
    else if(header.contains('\t'))
        separator = '\t';
    else
        separator = ',';

    bool hasHeader = false;
    QStringList headerFields = header.split(separator, Qt::SkipEmptyParts);
    if(headerFields.size() > 1)
    {
        QString secondField = headerFields.at(1).trimmed().remove('"');
        if(separator == ';')
            secondField.replace(',', '.');

        bool isNumber;
        secondField.toDouble(&isNumber);
        hasHeader = !isNumber;
    }

    bool readFirstLineAsData = !hasHeader;
    while (readFirstLineAsData || !in.atEnd())
    {
        QString line;
        int lineNo = lineCount;
        if(readFirstLineAsData) {
            line = header;
            readFirstLineAsData = false;
        } else {
            ++lineCount;
            lineNo = lineCount;
            line = in.readLine();
        }

        QString ln = line.trimmed();
        if(ln.isEmpty())
            continue;

        QStringList fields = ln.split(separator, Qt::SkipEmptyParts);
        if(fields.size() < 3) {
            error += QString("Error reading CSV row in line %1.\n").arg(lineNo);
            continue;
        }

        QString rclId = fields.first().trimmed().remove('"');
        fields.removeFirst();
        if(fields.size() % 2 != 0) {
            error += QString("Incomplete coordinate pair in line %1.\n").arg(lineNo);
            continue;
        }

        dwRCoordList rcl;
        rcl.setId(rclId);

        bool valid = true;
        for(int i = 0; i < fields.size(); i += 2)
        {
            QString xText = fields.at(i).trimmed().remove('"');
            QString yText = fields.at(i + 1).trimmed().remove('"');
            if(separator == ';') {
                xText.replace(',', '.');
                yText.replace(',', '.');
            }

            bool xOk;
            bool yOk;
            double x = xText.toDouble(&xOk);
            double y = yText.toDouble(&yOk);
            if(!xOk || !yOk) {
                valid = false;
                break;
            }
            rcl.push_back(realCoord(x, y));
        }

        if(!valid) {
            error += QString("Error reading coordinates in line %1.\n").arg(lineNo);
        } else if(rcl.size() > 0) {
            push_back(rcl);
        }
    }

    if(rclList.empty())
        error += QString("No landmark configurations found in %1").arg(resources);

    return error;
}

void dwRclList::fromVector(const std::vector< dwRCoordList > &inVec)
{
    rclList = inVec;
    minRcListSize = rclList[0].size();
    maxRcListSize = minRcListSize;
}

QString dwRclList::toTps(void) const
{
	QString output;
	for(unsigned i = 0; i < rclList.size(); ++i){
		output += rclList[i].toTps();
	}
	return output;
}

QString dwRclList::toXml(void) const
{
	QString output;
	for(unsigned i = 0; i < rclList.size(); ++i){
		output += rclList[i].toXml();
	}
	return output;
}

QString dwRclList::toCsv(void) const
{
    QString output = "id";
    output += ";";
    for (int i=0; i < maxRcListSize; ++i)
    {
        QString valString = QString::number(i+1);
        output += "x"+valString+";";
        output += "y"+valString+";";
    }
    output += "\n";

    for(unsigned i = 0; i < rclList.size(); ++i){
        output += rclList[i].toCsv();
    }
    return output;
}
void dwRclList::fromFile(const QString & resources)
{
	QFile in_file(resources); 
	if (!in_file.open(QIODevice::ReadOnly | QIODevice::Text))
		return;

	QTextStream in(&in_file);
	id = resources;
	while (!in.atEnd()) {
		dwRCoordList rcl(in);
		rclList.push_back(rcl);
	}
	for(unsigned i = 0; i < rclList.size(); ++i){
		int size = rclList[i].size();
		if(size > maxRcListSize)
			maxRcListSize = size;
	}
	minRcListSize = maxRcListSize;
	for(unsigned i = 0; i < rclList.size(); ++i){
		int size = rclList[i].size();
		if(size < minRcListSize)
			minRcListSize = size;
	}
}

//2010-10-27 clear list at the beginning
void dwRclList::fromImgDir(const QDir & inDir)
{
    rclList.clear();
    id = inDir.dirName();
    QStringList extList = (QStringList() << "*.dw.png" << "*.dw.jpg" << "*.dw.jpeg");
    QFileInfoList hivList = inDir.entryInfoList(extList, QDir::Files, QDir::Name );
    for (int j = 0; j < hivList.size(); ++j) {
        QFileInfo localFileInfo = hivList.at(j);
        QString fileName = localFileInfo.absoluteFilePath();
        dwImage img(fileName);
        WingInfo localInfo;
        localInfo.fromImg(img);
        dwRCoordList rcl(localInfo.getLandmarks());
        rcl.setId(localFileInfo.absoluteFilePath());
        rclList.push_back(rcl);
    }
    for(unsigned i = 0; i < rclList.size(); ++i){
        int size = rclList[i].size();
        if(size > maxRcListSize)
            maxRcListSize = size;
    }
    minRcListSize = maxRcListSize;
    for(unsigned i = 0; i < rclList.size(); ++i){
        int size = rclList[i].size();
        if(size < minRcListSize)
            minRcListSize = size;
    }
}

// Superimpose landmarks to provided reference.
// Return procrustes distance to reference.
double dwRclList::superimpose(const dwRCoordList & reference)
{
	center();
	scale();
	return superimpose_once(reference); 
}

// Superposition according to Rohlf and Slice 1990.
dwRCoordList dwRclList::superimposeGPA(void)
{
	if(rclList.size() == 0)
		return dwRCoordList();
	const double diff_thd = 0.0000001;
	center();
	scale();
	rotate2first(); // step 2
	dwRCoordList Y = average();	//step 3
    double Sr = rclList.size() * (1 - traceABt(Y,Y));  // step4
	double SrStarStar = Sr; 
	std::vector< double > ro(rclList.size(), 1.0); //step5
	do{ // step 6
		Sr = SrStarStar;
		rotate2reference(Y);
		scale(ro);
		dwRCoordList Ystar = average();	
		std::vector< double > roStar_ro(rclList.size(), 1.0); 
		for(unsigned i = 0; i < rclList.size(); ++i){
            double traceXiYstar = traceABt(rclList[i], Ystar);
            double traceXiXi =  traceABt(rclList[i], rclList[i]);
            double traceYstarYstar = traceABt(Ystar, Ystar);

            Q_ASSERT(traceXiXi != 0);
            Q_ASSERT(traceYstarYstar != 0);
            Q_ASSERT(traceXiYstar > 0);
            Q_ASSERT(traceXiXi * traceYstarYstar > 0);

            roStar_ro[i] = sqrt(traceXiYstar /( traceXiXi * traceYstarYstar ));
		}
		scale(roStar_ro);
		std::vector< double > roStar(rclList.size(), 1.0); 
		for(unsigned i = 0; i < rclList.size(); ++i){
			roStar[i] = roStar_ro[i] * ro[i]; //roStar_ro is now roStar
		}

		dwRCoordList YstarStar = average();
		SrStarStar = rclList.size() * (1 - traceABt(YstarStar,YstarStar));
		Y = YstarStar;
		ro = roStar;
	}while(Sr - SrStarStar > diff_thd);
	return Y;
}

// Step 2 of Rohlf and Slice 1990.
void dwRclList::rotate2first(void)
{
	for(unsigned i = 1; i < rclList.size(); ++i){
		rclList[i].rotate2reference(rclList[0]);
	}
}

void dwRclList::rotate2reference(dwRCoordList & reference)
{
	for(unsigned i = 0; i < rclList.size(); ++i){
		rclList[i].rotate2reference(reference);
	}
}

void dwRclList::scale( std::vector< double > & factor)
{
        if(factor.size() != rclList.size())
                return;
        for(unsigned i = 0; i < rclList.size(); ++i){
                rclList[i].scale(factor[i]);
        }
}

//Flip points verticaly for transformation between bitmap and cartesian coordinates
void dwRclList::flip( const int height)
{
    for(unsigned i = 0; i < rclList.size(); ++i){
        rclList[i].flip(height);
    }
}

double dwRclList::superimpose_once(const dwRCoordList & reference)
{
	double diff = 0.0;
	for(unsigned i = 0; i < rclList.size(); ++i){
		diff += rclList[i].superimpose(reference);
	}

	return diff;
}

// Calculate average configuration of landmarks. 
dwRCoordList dwRclList::average(void) const
{	
	realCoord nullCoord(0.0, 0.0);
	std::vector< realCoord > mean(minRcListSize, nullCoord);

    for(unsigned j = 0; j < rclList.size(); ++j)
    {
        dwRCoordList theList = rclList[j];
        std::vector< realCoord > rclVec = theList.list();
        for(int i = 0; i < minRcListSize; ++i)
            mean[i]+=rclVec[i];
    }

    for(unsigned i = 0; i < mean.size(); ++i){
        mean[i] *= 1.0/rclList.size();
	}
	dwRCoordList meanList(mean);
	return meanList;
}

void dwRclList::center(void)
{
    for(unsigned i = 0; i < rclList.size(); ++i)
        rclList[i].center();
}

void dwRclList::scale(void)
{
    for(unsigned i = 0; i < rclList.size(); ++i){
        double cs = rclList[i].centroidSize();
        if(cs == 0)
            continue;
        rclList[i].scale(1.0/cs);
    }

}

int dwRclList::getMinSize(void) const
{
	return minRcListSize;
}

bool dwRclList::setValidSize(const int size)
{
	for(unsigned i = 0; i < rclList.size(); ++i){
		bool succes = rclList[i].setValidSize(size);
		if(!succes) 
			return false;
	}
	return true;
}

void dwRclList::setId(QString inId)
{
    id = inId;
}

QString dwRclList::getId() const
{
    return id;
}

std::vector< QString >  dwRclList::getIdList() const
{
    std::vector< QString > outList;

    for(unsigned i = 0; i < rclList.size(); ++i)
    {
        dwRCoordList theList = rclList[i];
        outList.push_back(theList.getId());
    }
    return outList;
}
std::vector< QString > dwRclList::oneOutlier(unsigned index)
{
    index = index - 1; // indexing from 0
    dwRCoordList mean = superimposeGPA();

    std::vector< std::pair<double, QString> > pairVec;
    for(unsigned i = 0; i < rclList.size(); ++i)
    {
        dwRCoordList theRcl = rclList[i];
        double maxDist = theRcl.find_distance(mean, index);
        std::pair< double, QString > thePair = {maxDist, theRcl.getId()};
        pairVec.push_back(thePair);
    }

    // sort from large to small MD
    sort(pairVec.begin(), pairVec.end(), std::greater<>());
    std::vector< QString > outStrList;
    for(unsigned i = 0; i < pairVec.size(); ++i)
    {
        outStrList.push_back(pairVec.at(i).second);
    }
    return outStrList;
}
QString dwRclList::isSizeOk(void) const
{
    QString outString;
    if(minRcListSize < 3)
    {
        outString += "At least one of the images has fewer than 3 landmarks:\n";
        outString += sizeOutliers();
        return outString;
    }
    if(minRcListSize != maxRcListSize)
    {
        outString += "At least one of the images differs in number of landmarks:\n";
        outString += sizeOutliers();
        return outString;
    }
    return outString;
}

// find elements of rclList with unexpected number of lenamarks
QString dwRclList::sizeOutliers(void) const
{
    QString outString;
    unsigned theSize = rclList[0].size();
    if(theSize < 3)
    {
        outString += rclList[0].getId();
        return outString;
    }

    for(unsigned i = 1; i < rclList.size(); ++i){
        if(rclList[i].size() < 3)
        {
            outString += rclList[0].getId();
            return outString;
        }
        if(rclList[i].size() != theSize)
        {
            outString += rclList[0].getId();
            return outString;
        }
    }
    return outString;
}

//Calculate average centroid size of the list.
double dwRclList::meanCS(void) const
{
    double totalCS = 0;
    int count = 0;
    for(unsigned i = 0; i < rclList.size(); ++i){
        dwRCoordList rcl = rclList[i]; //needed because centroidSize is not const.
        totalCS += rcl.centroidSize();
        ++count;
    }
    if(count)
        return totalCS/count;
    else
        return 0.0;
}

//Size of the rclList.
unsigned dwRclList::size(void) const
{
	return rclList.size();
}

std::vector< double > dwRclList::find_distances(const dwRCoordList & constLst) const
{
	std::vector< double > outLst(rclList.size(), -1.0);
	for(unsigned i = 0; i < rclList.size(); i++){
		dwRCoordList theLst = constLst;
		outLst[i] = theLst.superimpose(rclList[i]);
	}
	return outLst;
}

std::vector< dwRCoordList > dwRclList::list(void) const
{
	return rclList;
}

std::vector< realCoord > dwRclList::points() const
{
    std::vector< realCoord > outVec;
    for(unsigned i = 0; i < rclList.size(); ++i){
        dwRCoordList theLst = rclList[i];
        std::vector< realCoord > theVec = theLst.list();
        outVec.insert(outVec.end(), theVec.begin(), theVec.end());
    }

    return outVec;
}

dwRclList::~dwRclList(void)
{
	rclList.clear();
}

//Convert data from directory tree to xml.
//zniezalezne od tej klasy przeniesc???
QString dir2xml(const QDir & inDir) 
{
    // QString dirName = inDir.dirName();//debug
	QString out = QString( "<directory>\n" );
	out += QString( "<directoryName>%1</directoryName>\n" ).arg( inDir.dirName() );

	dwRclList localRcll;
	localRcll.fromImgDir(inDir);
	out += localRcll.toXml();

	QFileInfoList dirList = inDir.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name );
	for (int j = 0; j < dirList.size(); ++j) {
		QFileInfo localFileInfo = dirList.at(j);
        // QString localDirName = localFileInfo.fileName();//debug
		QDir localDir(localFileInfo.absoluteFilePath());
		out += dir2xml(localDir);
	}
	out += "</directory>\n";
	return out;
}
//Convert data from directory tree to tps.
//zniezalezne od tej klasy przeniesc???
QString dir2tps(const QDir & inDir) 
{
    // QString dirName = inDir.dirName();//debug
	QString out;

	dwRclList localRcll;
	localRcll.fromImgDir(inDir);
	out += localRcll.toTps();

	QFileInfoList dirList = inDir.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name );
	for (int j = 0; j < dirList.size(); ++j) {
		QFileInfo localFileInfo = dirList.at(j);
        // QString localDirName = localFileInfo.fileName();//debug
		QDir localDir(localFileInfo.absoluteFilePath());
		out += dir2tps(localDir);
	}
	return out;
}

//update one of the rcl when image changed
bool dwRclList::update(QString path)
{
    for(unsigned i = 0; i < rclList.size(); ++i){
        dwRCoordList rcl = rclList[i];
        if(rcl.getId() == path){
            dwImage img(path);
            if(img.isNull()) return false;
            WingInfo localInfo;
            localInfo.fromImg(img);
            rcl.fromRealPxls(localInfo.getLandmarks());
            rclList[i] = rcl;
            return true;
        }
    }
    return false;
}

//remove one of the rcl associated with path
bool dwRclList::erase(QString path)
{
    for(unsigned i = 0; i < rclList.size(); ++i){
        if(rclList[i].getId() == path){
            rclList.erase(rclList.begin() + i);
            return true;
        }
    }
    return false;
}

// Remove the first item whose ID matches inId.
bool dwRclList::removeById(const QString &inId)
{
    for(unsigned i = 0; i < rclList.size(); ++i)
    {
        if(rclList[i].getId() == inId)
        {
            rclList.erase(rclList.begin() + i);
            return true;
        }
    }
    return false;
}

//remove all
void dwRclList::clear()
{
    rclList.clear();
}

// output coordinates as vector graphics in svg format
QString dwRclList::toSVG(const QString & fileName, dwImage & image) const
{
    QString outString("<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"no\"?> \n");
    outString += QString("<svg \n");
    outString += QString("xmlns:xlink=\"http://www.w3.org/1999/xlink\" \n");
    outString += QString("xmlns:sodipodi=\"http://sodipodi.sourceforge.net/DTD/sodipodi-0.dtd\" \n");
    outString += QString("xmlns:inkscape=\"http://www.inkscape.org/namespaces/inkscape\" \n");
    outString += QString("width=\"%1\"  \n").arg(image.width());
    outString += QString("height=\"%2\" \n").arg(image.height()); //%2 to prawdopodobnie pomylka
    outString += QString("> \n");

    outString += QString("<g \n");
    outString += QString("inkscape:groupmode=\"layer\" \n");
    outString += QString("id=\"layer2\" \n");
    outString += QString("inkscape:label=\"bitmap\" \n");
    outString += QString("sodipodi:insensitive=\"true\" \n");
    outString += QString("> \n");

    outString += QString("<image \n");
    outString += QString("xlink:href=\"%1\" \n").arg(fileName);
    outString += QString("width=\"%1\"  \n").arg(image.width());
    outString += QString("height=\"%2\" \n").arg(image.height());
    outString += QString("/> \n");
    outString += QString("</g> \n");

    outString += QString("<g \n");
    outString += QString("inkscape:groupmode=\"layer\" \n");
    outString += QString("id=\"layer1\" \n");
    outString += QString("inkscape:label=\"dots\" \n");
    outString += QString("> \n");

    for(unsigned i = 0; i < rclList.size(); ++i){
        outString += rclList[i].listToSVG();
    }

    outString += QString("</g> \n");

    outString += "</svg> \n";
    return outString;
}

// output coordinates as pair of number in a line
QString dwRclList::toTxt() const
{
    QString outString;

    for(unsigned i = 0; i < rclList.size(); ++i){
        outString += rclList[i].listToTxt();
    }
    return outString;
}

void dwRclList::setCoord(unsigned rclNo, unsigned coordNo, realCoord inCoord)
{
    rclList[rclNo].setCoord(coordNo, inCoord);
}