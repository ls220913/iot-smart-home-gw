#ifndef RECOGNIZER_H
#define RECOGNIZER_H

#include <windows.h>
#include <vector>
#include <QtWidgets>
#include "databasemanger.h"
#include <opencv2/opencv.hpp>
#include <opencv2/face.hpp>
using namespace cv::face;
using namespace cv;
using namespace std;

class Recognizer
{
public:
    /**
     * @brief 构造方法会自动加载已有的模型文件，如果没有会自动创建
     */
    Recognizer();
    ~Recognizer();
    /**
     * @brief 模型训练，学习人脸是谁
     * @param src 待学习的人脸图像
     * @param facevec 人脸区域
     * @param name 对应的人名
     * @return 学习完毕返回1，否则返回0。在达成学习目标前，需要反复输入学习样本进行学习，直到返回1
     */
    int learnAndtrain(const Mat &src, const vector<Rect> &facevec, const QString &name);
    /**
     * @brief 检测是否有已录入的人脸
     * @param src 人脸图像
     * @param facevec 人脸区域
     * @param conflimit 识别可信度，数字越小可信度越高（要求越严格），默认是80
     * @return 如果识别到已录入的人脸返回人名，否则返回空对象
     */
    QString checkFace(Mat &src, vector<Rect> &facevec, int conflimit = 80);

    /**
     * @brief 设置学习状态，当开始学习后需要置学习状态为true
     * @param state
     */
    void setStudyState(bool state){isStudy = state;}

private:
    //创建人脸识别器指针
    Ptr<FaceRecognizer> recognizer; 
    //创建人脸矩形容器
    vector<Rect> facevec;
    //保存人脸模型的容器
    vector<Mat> studyVec;
    //标志学习状态
    bool isStudy;
};


/**
 * @brief putTextHusky 中文输出封装，用opencv自带的无法输出中文
 * @param dst 文字显示的源图像
 * @param str 显示的文字
 * @param org 显示的原点位置
 * @param color 字体颜色
 * @param fontSize 字体大小
 * @param fn 字体名，默认是Arial
 * @param italic 倾斜
 * @param underline 下划线
 */
void putTextHusky(Mat &dst, const char *str, Point org, Scalar color, int fontSize,
    const char *fn = "Arial", bool italic = false, bool underline = false);


#endif // RECOGNIZER_H
