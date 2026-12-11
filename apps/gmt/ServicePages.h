// Servis sekmeleri: Kalibrasyon, Sayaçlar, Olay Kayıtları.
#pragma once

#include <QVector>
#include <QWidget>

class AppContext;
class QDoubleSpinBox;
class QLabel;
class QPushButton;
class QTableWidget;

class ServicePage : public QWidget
{
    Q_OBJECT
public:
    explicit ServicePage(AppContext *ctx, QWidget *parent = nullptr);

protected:
    virtual void updateUi() = 0;
    void registerButton(QPushButton *b, bool adminOnly);
    void refreshButtons();
    bool checkConnected();

    AppContext *m_ctx;

private:
    struct Btn { QPushButton *b; bool adminOnly; };
    QVector<Btn> m_buttons;
};

class CalibrationPage : public ServicePage
{
    Q_OBJECT
public:
    explicit CalibrationPage(AppContext *ctx, QWidget *parent = nullptr);

public slots:
    bool readFromEcu();
    void writeToEcu();
    void loadFile();
    void saveFile();

protected:
    void updateUi() override;

private:
    struct Param {
        QString name, label, unit;
        uint32_t addr;
        bool isSigned;
        double factor, min, max;
    };
    QVector<Param> m_params;
    QVector<double> m_ecuValues;
    QVector<QDoubleSpinBox *> m_edits;
    QTableWidget *m_table;
    QLabel *m_status;
};

class CountersPage : public ServicePage
{
    Q_OBJECT
public:
    explicit CountersPage(AppContext *ctx, QWidget *parent = nullptr);

public slots:
    bool readCounters();
    void resetCounters();

protected:
    void updateUi() override;

private:
    void resetIds(uint8_t id, const QString &label);
    QTableWidget *m_table;
    QLabel *m_status;
};

class EventLogPage : public ServicePage
{
    Q_OBJECT
public:
    explicit EventLogPage(AppContext *ctx, QWidget *parent = nullptr);

public slots:
    bool downloadLog();
    void deleteLog();
    void exportCsv();

protected:
    void updateUi() override;

private:
    QTableWidget *m_table;
    QLabel *m_status;
};
