#ifndef FACERECOGNIZERWIDGET_H
#define FACERECOGNIZERWIDGET_H
#include <windows.h>
#include <QWidget>
#include <QUdpSocket>
#include <QByteArray>
#include <QImage>
#include <QPixmap>
#include <QDateTime>
#include <QDir>
#include <QMessageBox>
#include <QFileDialog>
#include <QDebug>

#include <QSqlDatabase>
#include <QSqlQuery>
#include <QTimer>
#include "resourcedefines.h"
#include <opencv2/opencv.hpp>
#include <opencv2/face.hpp>

using namespace cv;
using namespace cv::face;
using namespace std;
#include "recognizer.h"
#include "facerecognitionworker.h"

namespace Ui {
class FaceRecognizerWidget;
}

class FaceRecognizerWidget : public QWidget
{
    Q_OBJECT

public:
    explicit FaceRecognizerWidget(QWidget *parent = nullptr);
    ~FaceRecognizerWidget();
private slots:
    //人脸学习
    void readyStudy();
    // UDP数据接收槽函数
    void readUdpData();
    // 截图按钮点击槽函数
    void on_PhotoButton_clicked();
    // 监控开关按钮点击槽函数
    void on_SwitchButton_clicked();

    void on_ResignButton_clicked();
signals:
    void opendoor();
private:
    Ui::FaceRecognizerWidget *ui;
    QUdpSocket *udpSocket;        // UDP套接字
    QByteArray mjpgBuffer;        // MJPG流缓存
    QImage currentFrame;          // 当前显示的帧

    FaceRecognitionWorker *worker;
    // 人脸识别相关新增成员
    Recognizer faceRecognizer;       // 人脸识别器
    QTimer *studyTimer;              // 人脸录入定时器
    CascadeClassifier faceClassifier;// 人脸检测分类器
    vector<Rect> detectedFaces;      // 检测到的人脸区域
    // 对当前帧执行人脸检测+识别
    void detectAndRecognizeFace(Mat &cvFrame);
    // 初始化人脸检测分类器
    void initFaceClassifier();
    void initWorker();
    void initUdp();
    void parseMjpgStream(const QByteArray &data);// 解析MJPG流
    void saveScreenshot();// 保存截图
    bool switchclicked = false;
    // 人脸识别处理

};

#endif // FACERECOGNIZERWIDGET_H
