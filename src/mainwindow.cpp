// src/mainwindow.cpp (v6.3 - Sửa lỗi build)
#include "mainwindow.h"
#include "videowidget.h"

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
{
    m_videoWidget = new VideoWidget(this);
    setCentralWidget(m_videoWidget);
    
    setWindowTitle("QC Video v1.0");
    // Đặt lại kích thước mặc định cho phù hợp với giao diện một cột
    resize(600, 800); 
}

MainWindow::~MainWindow() {}
