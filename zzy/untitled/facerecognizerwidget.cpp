#include "facerecognizerwidget.h"
#include "ui_facerecognizerwidget.h"

FaceRecognizerWidget::FaceRecognizerWidget(QWidget *parent) :
    QWidget(parent),
    ui(new Ui::FaceRecognizerWidget),
    worker(nullptr)
{
    ui->setupUi(this);
    initUdp();
    initWorker(); // 初始化工作线程
    studyTimer =new QTimer(this);
    connect(studyTimer,&QTimer::timeout,this,&FaceRecognizerWidget::readyStudy);

}

FaceRecognizerWidget::~FaceRecognizerWidget()
{
    if (worker) {
        worker->stopWorker();
        worker->wait();
        delete worker;
    }
    delete ui;
    delete udpSocket;
    delete studyTimer;
}

void FaceRecognizerWidget::readyStudy()
{
    if(currentFrame.isNull() || detectedFaces.empty()){
        return;
    }
    Mat cvFrame = Mat(currentFrame.height(), currentFrame.width(), CV_8UC3, currentFrame.bits(), currentFrame.bytesPerLine());
    cvtColor(cvFrame, cvFrame, COLOR_RGB2BGR);
    int ret = faceRecognizer.learnAndtrain(cvFrame, detectedFaces,ui->lineEdit_name->text());
    if(ret ==1){
        studyTimer->stop();
        faceRecognizer.setStudyState(false);
        QMessageBox::information(this, "成功", "人脸录入完成！");
        ui->lineEdit_name->clear();
    }
}

void FaceRecognizerWidget::on_PhotoButton_clicked()
{
    qDebug() << "[DEBUG] 点击信号触发了一次槽函数";
    if (currentFrame.isNull()) {
        qDebug() << "[FaceRecognizerWidget] 无视频画面可截图！";
        return;
    }
    qDebug() << "[FaceRecognizerWidget] 状态：正在截图...";
    saveScreenshot();

}
void FaceRecognizerWidget::initWorker()
{
    worker = new FaceRecognitionWorker(this);
    QString cascadePath="E:/OPENCV/opencv3.4-install/install/etc/haarcascades/haarcascade_frontalface_alt2.xml";
    worker->setClassifierPath(cascadePath);

     connect(worker, &FaceRecognitionWorker::resultReady, this, [this](const QImage &frame, int faceX, int faceY, int faceW, int faceH) {
        ui->Facelabel->setPixmap(QPixmap::fromImage(frame).scaled(
            ui->Facelabel->size(), Qt::KeepAspectRatio, Qt::SmoothTransformation));
        if(currentFrame.isNull() || faceX < 0) {
            detectedFaces.clear();
            return;
        }

        // 创建Mat
        Mat cvFrame = Mat(currentFrame.height(), currentFrame.width(), CV_8UC3, currentFrame.bits(), currentFrame.bytesPerLine());
        cvtColor(cvFrame, cvFrame, COLOR_RGB2BGR);

        // 构造人脸区域
        detectedFaces.clear();
        detectedFaces.push_back(Rect(faceX, faceY, faceW, faceH));

        // 执行识别
        QString userName = faceRecognizer.checkFace(cvFrame, detectedFaces);
        if(!userName.isEmpty()){
            qDebug() << "[FaceRecognizerWidget] 识别到：" << userName;
            if(userName == "yao"){
                qDebug()<<"[FaceRecognizerWidget] 识别到指定用户，执行开锁逻辑";
                emit opendoor(); // 触发开锁信号
                ui->Doorlabel->setText("开门");
                QTimer::singleShot(3000, this, [this]() {
                    ui->Doorlabel->setText("关门");
                });
            }
            // 把识别结果传给线程
            emit worker->setRecognitionResult(userName);
        } else {
            emit worker->setRecognitionResult("");
        }
    });

    worker->start();
}
void FaceRecognizerWidget::initFaceClassifier()
{
    QString cascadePath="E:/OPENCV/opencv3.4-install/install/etc/haarcascades/haarcascade_frontalface_alt2.xml";
    if(!faceClassifier.load(cascadePath.toStdString())){
        qDebug()<<"[FaceRecognizerWidget] 识别模型加载失败....";
    } else {
        qDebug()<<"[FaceRecognizerWidget] 识别模型加载成功！";
    }
}
void FaceRecognizerWidget::initUdp()
{
    udpSocket = new QUdpSocket(this);

    bool bindOk = udpSocket->bind(QHostAddress::Any, UDP_BIND_PORT);
    if (!bindOk) {
        qDebug() << "[FaceRecognizerWidget] UDP端口绑定失败：" << udpSocket->errorString();
    } else {
        qDebug() << "[FaceRecognizerWidget] UDP端口8888绑定成功，等待接收数据...";
    }

    connect(udpSocket, &QUdpSocket::readyRead, this, &FaceRecognizerWidget::readUdpData);
}
void FaceRecognizerWidget::readUdpData()
{
    int maxReadCount = 10;
    while (udpSocket->hasPendingDatagrams() && maxReadCount-- > 0) {
        QByteArray datagram;
        datagram.resize(udpSocket->pendingDatagramSize());
        udpSocket->readDatagram(datagram.data(), datagram.size());
        //处理视频流数据
        parseMjpgStream(datagram);
    }
}
// 解析MJPG流（处理UDP分包/粘包，提取完整JPG帧）
void FaceRecognizerWidget::parseMjpgStream(const QByteArray &data)
{
    mjpgBuffer.append(data);

    // 限制缓存大小，防止内存溢出和解析耗时
    const int MAX_BUFFER_SIZE = 2 * 1024 * 1024; // 2MB上限
    if (mjpgBuffer.size() > MAX_BUFFER_SIZE) {
        mjpgBuffer.clear();
        qDebug() << "[FaceRecognizerWidget] 缓存过大，清空";
        return;
    }

    // JPG帧头（0xFFD8）和帧尾（0xFFD9）
    int startIdx = mjpgBuffer.indexOf("\xFF\xD8");
    if (startIdx == -1)
        return;     // 无帧头，直接返回
    int endIdx = mjpgBuffer.indexOf("\xFF\xD9", startIdx);
    if (endIdx == -1) {
        mjpgBuffer = mjpgBuffer.mid(startIdx); // 保留帧头，等待下一包
        return;
    }

    QByteArray jpgData = mjpgBuffer.mid(startIdx, endIdx - startIdx + 2);
    // 清空已解析的缓存
    mjpgBuffer = mjpgBuffer.mid(endIdx + 2);
    // 加载并显示图像
    QImage image;
    if (!image.loadFromData(jpgData))
        return;
    currentFrame = image.convertToFormat(QImage::Format_RGB888); // 保存当前帧（用于截图）
    worker->setFrame(currentFrame);
}

//人脸检测和识别
void FaceRecognizerWidget::detectAndRecognizeFace(Mat &cvFrame)
{
    detectedFaces.clear();
    Mat grayFrame;
    cvtColor(cvFrame, grayFrame, COLOR_BGR2GRAY);
    faceClassifier.detectMultiScale(grayFrame, detectedFaces, 1.1, 3, 0, Size(50, 50));
    if(detectedFaces.empty())
        return;

    Rect faceRect = detectedFaces[0];
    rectangle(cvFrame, faceRect, Scalar(0, 0, 255), 2);
    QString userName = faceRecognizer.checkFace(cvFrame, detectedFaces);
    if(!userName.isEmpty()){
        Point textPos = faceRect.tl() - Point(0, 20);
        putTextHusky(cvFrame, userName.toLocal8Bit().data(),textPos, Scalar(0, 255, 0), 20);
        qDebug() << "[FaceRecognizerWidget] 识别到：" << userName;
        if(userName == "yao"){
            qDebug()<<"[FaceRecognizerWidget] 识别到指定用户，执行开锁逻辑";

        }
    }
}

// 保存截图（核心：将当前帧保存为文件）
void FaceRecognizerWidget::saveScreenshot()
{
    if (currentFrame.isNull()) {
        qDebug() << "[FaceRecognizerWidget] 无画面可保存！";
        return;
    }

    // 生成文件
    QString timeStr = QDateTime::currentDateTime().toString("yyyyMMdd_hhmmss");
    QString fileName = QString("screenshot_%1.jpg").arg(timeStr);
    QString savePath = QFileDialog::getSaveFileName(this,
                                                    tr("保存截图"),
                                                    fileName,
                                                    tr("JPEG图片 (*.jpg *.jpeg);;所有文件 (*.*)")
                                                );
    if(savePath.isEmpty()){
        qDebug()<<"[FaceRecognizerWidget] 用户取消了截图保存";
        return;
    }
    // 保存图片
    if (currentFrame.save(savePath)) {
        qDebug() << "[FaceRecognizerWidget] 截图已保存："<<savePath;
    } else {
        qDebug() << "[FaceRecognizerWidget] 截图保存失败！";
    }
}

void FaceRecognizerWidget::on_SwitchButton_clicked()
{
    if(!switchclicked){
        ui->SwitchButton->setText("关闭监控");
        // 发送get_stream指令，请求MJPG-streamer开始推流
        QByteArray cmd = UDP_CMD_GET_STREAM;
        udpSocket->writeDatagram(cmd, QHostAddress(UDP_SERVER_IP), UDP_BIND_PORT);
        qDebug() << "[FaceRecognizerWidget] 正在连接视频流...";
    }else {
        ui->SwitchButton->setText("开启监控");
        // 发送stop_stream指令，停止MJPG-streamer推流
        QByteArray cmd = UDP_CMD_STOP_STREAM;
        udpSocket->writeDatagram(cmd, QHostAddress(UDP_SERVER_IP), UDP_BIND_PORT);
        qDebug() << "[FaceRecognizerWidget] 停止连接视频流...";
        ui->Facelabel->clear();
        currentFrame = QImage();
        detectedFaces.clear();
    }
    switchclicked=!switchclicked;
}

void FaceRecognizerWidget::on_ResignButton_clicked()
{
    QString userName = ui->lineEdit_name->text();
    if(userName.isEmpty()){
        QMessageBox::warning(this,"警告", "请输入姓名！");
        return;
    }
    faceRecognizer.setStudyState(true);
    studyTimer->start(100);
    QMessageBox::information(this, "提示", "请正对摄像头，正在采集人脸样本...");
}



