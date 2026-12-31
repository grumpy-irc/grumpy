//This program is free software: you can redistribute it and/or modify
//it under the terms of the GNU General Public License as published by
//the Free Software Foundation, either version 3 of the License, or
//(at your option) any later version.

//This program is distributed in the hope that it will be useful,
//but WITHOUT ANY WARRANTY; without even the implied warranty of
//MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
//GNU General Public License for more details.

// Copyright (c) Petr Bena 2015 - 2026

#include "proxy.h"
#include "grumpyconf.h"
#include "messagebox.h"
#include "ui_proxy.h"
#include "mainwindow.h"
#include <QNetworkProxy>

using namespace GrumpyIRC;

//! Proxy that was used last time, it doesn't need to be the one from configuration, because user may decide not to remember it
static QNetworkProxy &LastProxy()
{
    static QNetworkProxy proxy(QNetworkProxy::NoProxy);
    return proxy;
}

static QNetworkProxy SetProxy(int type, QString host, unsigned int port, QString name, QString pass)
{
    QNetworkProxy proxy(GrumpyConf::GetQtProxyType(type));
    if (proxy.type() != QNetworkProxy::NoProxy)
    {
        proxy.setHostName(host);
        proxy.setPort(port);
        proxy.setUser(name);
        proxy.setPassword(pass);
    }
    LastProxy() = proxy;
    QNetworkProxy::setApplicationProxy(proxy);
    MainWindow::Main->ToggleProxy(proxy.type() != QNetworkProxy::NoProxy);
    return proxy;
}

void Proxy::Init()
{
    if (CONF->UsingProxy())
    {
        QNetworkProxy ps = CONF->GetProxy();
        SetProxy(CONF->ProxyType(), ps.hostName(), ps.port(), ps.user(), ps.password());
    }
}

Proxy::Proxy(QWidget *parent) : QDialog(parent), ui(new Ui::Proxy)
{
    this->ui->setupUi(this);
    this->ui->comboBox->addItem("None");
    this->ui->comboBox->addItem("Socks 5");
    this->ui->comboBox->addItem("Http");
    this->ui->comboBox->addItem("Http (caching proxy)");
    this->ui->comboBox->addItem("Ftp");
    this->ui->comboBox->setCurrentIndex(CONF->ProxyType());
    if (CONF->UsingProxy())
    {
        QNetworkProxy ps = CONF->GetProxy();
        this->ui->checkBox->setChecked(true);
        this->ui->lineEdit->setText(ps.hostName());
        this->ui->lineEdit_2->setText(QString::number(ps.port()));
        this->ui->lineEdit_3->setText(ps.user());
        this->ui->lineEdit_4->setText(ps.password());
    }
}

void Proxy::Enable(bool b)
{
    if (!b)
    {
        QNetworkProxy::setApplicationProxy(QNetworkProxy::NoProxy);
        return;
    }
    QNetworkProxy proxy = LastProxy();
    if (proxy.type() == QNetworkProxy::NoProxy)
        proxy = CONF->GetProxy();
    if (proxy.type() == QNetworkProxy::NoProxy)
    {
        // Don't pretend that proxy is enabled, all connections would be direct
        MainWindow::Main->ToggleProxy(false);
        MessageBox::Error("Proxy", "There is no proxy configured, please configure it first", MainWindow::Main);
        return;
    }
    QNetworkProxy::setApplicationProxy(proxy);
}

Proxy::~Proxy()
{
    delete this->ui;
}

void Proxy::accept()
{
    QNetworkProxy proxy = SetProxy(this->ui->comboBox->currentIndex(), this->ui->lineEdit->text(), this->ui->lineEdit_2->text().toUInt(),
               this->ui->lineEdit_3->text(), this->ui->lineEdit_4->text());
    if (this->ui->checkBox->isChecked())
    {
        CONF->SetProxy(this->ui->comboBox->currentIndex());
        CONF->SetProxy(proxy);
    }

    QDialog::accept();
}

void Proxy::on_comboBox_currentIndexChanged(int index)
{
    bool visible = index != 0;
    this->ui->label_5->setEnabled(visible);
    this->ui->label->setEnabled(visible);
    this->ui->label_4->setEnabled(visible);
    this->ui->label_3->setEnabled(visible);
    this->ui->lineEdit->setEnabled(visible);
    this->ui->lineEdit_2->setEnabled(visible);
    this->ui->lineEdit_3->setEnabled(visible);
    this->ui->lineEdit_4->setEnabled(visible);
}
