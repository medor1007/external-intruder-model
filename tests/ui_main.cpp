#include <QApplication>
#include <iostream>
void testUi();
int main(int argc,char** argv) {
    QApplication app(argc,argv);
    app.setQuitOnLastWindowClosed(false);
    try {
        testUi();
        std::cout << "Проверка окон завершена\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
