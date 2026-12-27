#pragma once
#include <QProcessEnvironment>

inline QProcessEnvironment localProcessEnvironment()
{
    auto environment = QProcessEnvironment::systemEnvironment();
    environment.remove("MOKOU_API_KEY");
    environment.remove("OPENAI_API_KEY");
    return environment;
}
