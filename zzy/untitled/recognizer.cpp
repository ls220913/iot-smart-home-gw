/**
 ** @author:    焦岳
 ** @date:	    2024.5.29
 ** @brief:     封装opencv识别器
 */

#include "recognizer.h"

Recognizer::Recognizer()
{
    isStudy = false;
    //创建文件对象
    QFile file("face.xml");
    //判断文件是否存在
    if(file.exists())
    {
        //如果文件存在就加载模型文件
        recognizer = FaceRecognizer::load<LBPHFaceRecognizer>("face.xml");
        qDebug() << "[Recognizer] 加载已有人脸模型文件 face.xml 成功";
    }
    else
    {
        //如果文件不存在就创建空的人脸识别器
        recognizer = LBPHFaceRecognizer::create();
        qDebug() << "[Recognizer] 未找到人脸模型文件，创建新的LBPH识别器";
    }
}

Recognizer::~Recognizer()
{
    if (recognizer)
    {
        recognizer.release();
    }
    qDebug() << "[Recognizer] 识别器资源已释放";
}


int Recognizer::learnAndtrain(const Mat &src, const vector<Rect> &facevec, const QString &name)
{
    //判断是否识别到人脸
    if(facevec.size()<=0)
    {
        return 0;
    }
    //判断学习人脸的个数
    if(studyVec.size() == 10)
    {
        //获取输入的名字
        //创建标签容器(数据库)
        vector<int> labels;
        int userId = DataBaseManger::getInstance().insertUser(name);
        if (userId == -1)
        {
            qDebug() << "[learnAndtrain] 用户名插入数据库失败，终止训练";
            studyVec.clear();
            isStudy = false;
            return 0;
        }
        labels.insert(labels.begin(), 10, userId);
        //机器学习并更新
        recognizer->update(studyVec,labels);
        //保存数据模型
        recognizer->save("face.xml");
        //消息提示框
        //QMessageBox::information(this,"提示","恭喜你，录入成功！");
        //停止学习
        isStudy = false;
        //数据清空
        studyVec.clear();

        return 1;
    }
    else
    {
        //截取人脸区域的图像
        Mat f = src(facevec[0]);
        //色彩空间转换（灰度）
        cvtColor(f,f,CV_BGR2GRAY);
        //统一尺寸
        cv::resize(f,f,Size(100,100));
        //往容器中添加数据
        studyVec.push_back(f);
        qDebug() << "[learnAndtrain] 当前人脸数：" << studyVec.size();

        return 0;
    }
}

QString Recognizer::checkFace(Mat &src, vector<Rect> &facevec, int conflimit)
{
    //判断是否有人脸        机器学习状态  人脸识别器为空
    if(facevec.size()<=0 || isStudy || recognizer->empty())
    {
        return QString();
    }
    //截取人脸区域
    Mat f = src(facevec[0]);
    //色彩空间转换（灰度）
    cvtColor(f,f,CV_BGR2GRAY);
    //修改成机器学习一样的尺寸
    cv::resize(f,f,Size(100,100));
    //保存结果的值
    int label = -1;
    double confidence = 0.0;
    //预测
    recognizer->predict(f,label,confidence);
    qDebug()<<confidence;
    //判断是否找到人脸
    if(label != -1 && confidence < conflimit)
    {
        //获取名字
        QString name = DataBaseManger::getInstance().selectUser(label);

        return name;
    }

    return QString();
}

/****************************下面是封装的中文处理接口***************************************/
//和上面训练没有关系
void GetStringSize(HDC hDC, const char* str, int* w, int* h)
{
    SIZE size;
    GetTextExtentPoint32A(hDC, str, strlen(str), &size);
    if (w != 0) *w = size.cx;
    if (h != 0) *h = size.cy;
}

void putTextHusky(Mat &dst, const char* str, Point org, Scalar color, int fontSize, const char* fn, bool italic, bool underline)//后俩参数：斜体，下划线
{
    CV_Assert(dst.data != 0 && (dst.channels() == 1 || dst.channels() == 3));

    int x, y, r, b;
    if (org.x > dst.cols || org.y > dst.rows) return;
    x = org.x < 0 ? -org.x : 0;
    y = org.y < 0 ? -org.y : 0;

    LOGFONTA lf;
    lf.lfHeight = -fontSize;
    lf.lfWidth = 0;
    lf.lfEscapement = 0;
    lf.lfOrientation = 0;
    lf.lfWeight = 5;
    lf.lfItalic = italic;   //斜体
    lf.lfUnderline = underline; //下划线
    lf.lfStrikeOut = 0;
    lf.lfCharSet = DEFAULT_CHARSET;
    lf.lfOutPrecision = 0;
    lf.lfClipPrecision = 0;
    lf.lfQuality = PROOF_QUALITY;
    lf.lfPitchAndFamily = 0;
    strcpy_s(lf.lfFaceName, fn);

    HFONT hf = CreateFontIndirectA(&lf);
    HDC hDC = CreateCompatibleDC(0);
    HFONT hOldFont = (HFONT)SelectObject(hDC, hf);

    int strBaseW = 0, strBaseH = 0;
    int singleRow = 0;
    char buf[1 << 12];
    strcpy_s(buf, str);
    char *bufT[1 << 12];  // 这个用于分隔字符串后剩余的字符，可能会超出。
    //处理多行
    {
        int nnh = 0;
        int cw, ch;

        const char* ln = strtok_s(buf, "\n", bufT);
        while (ln != 0)
        {
            GetStringSize(hDC, ln, &cw, &ch);
            strBaseW = max(strBaseW, cw);
            strBaseH = max(strBaseH, ch);

            ln = strtok_s(0, "\n", bufT);
            nnh++;
        }
        singleRow = strBaseH;
        strBaseH *= nnh;
    }

    if (org.x + strBaseW < 0 || org.y + strBaseH < 0)
    {
        SelectObject(hDC, hOldFont);
        DeleteObject(hf);
        DeleteObject(hDC);
        return;
    }

    r = org.x + strBaseW > dst.cols ? dst.cols - org.x - 1 : strBaseW - 1;
    b = org.y + strBaseH > dst.rows ? dst.rows - org.y - 1 : strBaseH - 1;
    org.x = org.x < 0 ? 0 : org.x;
    org.y = org.y < 0 ? 0 : org.y;

    BITMAPINFO bmp = { 0 };
    BITMAPINFOHEADER& bih = bmp.bmiHeader;
    int strDrawLineStep = strBaseW * 3 % 4 == 0 ? strBaseW * 3 : (strBaseW * 3 + 4 - ((strBaseW * 3) % 4));

    bih.biSize = sizeof(BITMAPINFOHEADER);
    bih.biWidth = strBaseW;
    bih.biHeight = strBaseH;
    bih.biPlanes = 1;
    bih.biBitCount = 24;
    bih.biCompression = BI_RGB;
    bih.biSizeImage = strBaseH * strDrawLineStep;
    bih.biClrUsed = 0;
    bih.biClrImportant = 0;

    void* pDibData = 0;
    HBITMAP hBmp = CreateDIBSection(hDC, &bmp, DIB_RGB_COLORS, &pDibData, 0, 0);

    CV_Assert(pDibData != 0);
    HBITMAP hOldBmp = (HBITMAP)SelectObject(hDC, hBmp);

    //color.val[2], color.val[1], color.val[0]
    SetTextColor(hDC, RGB(255, 255, 255));
    SetBkColor(hDC, 0);
    //SetStretchBltMode(hDC, COLORONCOLOR);

    strcpy_s(buf, str);
    const char* ln = strtok_s(buf, "\n", bufT);
    int outTextY = 0;
    while (ln != 0)
    {
        TextOutA(hDC, 0, outTextY, ln, strlen(ln));
        outTextY += singleRow;
        ln = strtok_s(0, "\n", bufT);
    }
    uchar* dstData = (uchar*)dst.data;
    int dstStep = dst.step / sizeof(dstData[0]);
    unsigned char* pImg = (unsigned char*)dst.data + org.x * dst.channels() + org.y * dstStep;
    unsigned char* pStr = (unsigned char*)pDibData + x * 3;
    for (int tty = y; tty <= b; ++tty)
    {
        unsigned char* subImg = pImg + (tty - y) * dstStep;
        unsigned char* subStr = pStr + (strBaseH - tty - 1) * strDrawLineStep;
        for (int ttx = x; ttx <= r; ++ttx)
        {
            for (int n = 0; n < dst.channels(); ++n) {
                double vtxt = subStr[n] / 255.0;
                int cvv = vtxt * color.val[n] + (1 - vtxt) * subImg[n];
                subImg[n] = cvv > 255 ? 255 : (cvv < 0 ? 0 : cvv);
            }

            subStr += 3;
            subImg += dst.channels();
        }
    }

    SelectObject(hDC, hOldBmp);
    SelectObject(hDC, hOldFont);
    DeleteObject(hf);
    DeleteObject(hBmp);
    DeleteDC(hDC);
}
