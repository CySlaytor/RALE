#pragma once

#include <QList>
#include <QMap>
#include <QNetworkAccessManager>
#include <QPixmap>
#include <QPointer>
#include <QString>
#include <QStringList>

#include <functional>
#include <memory>

namespace RALE {

class ImageCache {
  public:
    static void Clear();

    /// Attempts to locate the "Badge" directory relative to the loaded file.
    /// Standard RA Structure: ~RACache\Data\User.txt -> ~RACache\Badge\Image.png
    static void ConfigureLocalPaths(const QString& loadedFilePath);

    static QPixmap GetBadge(const QString& badgeName, std::function<void(const QPixmap&)> callback = nullptr, QObject* context = nullptr);

    static QString LocalBadgeDirectory;

  private:
    static QString GetCacheDir();
    static QPixmap CreatePlaceholder();
    static QPixmap LoadImageSafe(const QString& path);

    struct CallbackEntry {
        QPointer<QObject> context;
        bool hasContext = false;
        std::function<void(const QPixmap&)> callback;
    };

    static QMap<QString, QPixmap> _memoryCache;
    static QMap<QString, QList<CallbackEntry>> _pendingCallbacks;
    static QStringList _localBadgeDirectories;
    static std::unique_ptr<QNetworkAccessManager> _networkManager;
    static int _cacheGeneration;
};

} // namespace RALE
