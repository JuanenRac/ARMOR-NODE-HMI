// ARMOR-NODE-HMI - the words of the touch screen, in the eight languages of the ecosystem.
// Copyright (C) 2026 JuanenRac (Electro Hobby 3D). GPL-3.0-or-later.
//
// One table: a key and its eight texts (en, es, de, fr, it, ja, zh, pt). A key without a text in a language falls back to English, and the tests fail when a row has an empty
// text, so a text can never reach the screen in only some of the languages.
//
// The screen's font: the Latin languages (en, es, de, fr, it, pt) are drawn with the Latin font; Japanese and Chinese have a font of their own with only the glyphs these texts use
// (tools/make_fonts.py makes them, tests/check_font_glyphs.py checks that every character of this table and of main/ui.cpp has its glyph). All of them are always in the image.
// effective_language() is the rule that picks the language of the screen.
#pragma once
#include <array>
#include <cstddef>
#include <string_view>

namespace armor::screen {

constexpr std::array<std::string_view, 8> kLanguages{"en", "es", "de", "fr", "it", "ja", "zh", "pt"};

struct Row {
  std::string_view key;
  std::array<std::string_view, 8> text;   // in the order of kLanguages
};

// clang-format off
constexpr std::array<Row, 209> kRows{{
    {"web_button", {"Web", "Web", "Web", "Web", "Web", "Web", "网页", "Web"}},
    {"web_title", {"Web access", "Acceso web", "Webzugang", "Accès web", "Accesso web", "Web アクセス", "网页访问", "Acesso web"}},
    {"web_switch", {"Web access", "Acceso web", "Webzugang", "Accès web", "Accesso web", "Web アクセス", "网页访问", "Acesso web"}},
    {"web_edit", {"Changes from the web", "Cambios desde la web", "Änderungen über das Web", "Changements par le web", "Modifiche dal web", "Web からの変更", "网页设置", "Alterações pela web"}},
    {"web_on", {"On", "Encendido", "Ein", "Activé", "Attivo", "オン", "开启", "Ligado"}},
    {"web_switched_off", {"Off", "Apagado", "Aus", "Désactivé", "Spento", "オフ", "关闭", "Desligado"}},
    {"web_off", {"The web access is off.", "El acceso web está apagado.", "Der Webzugang ist aus.", "L'accès web est désactivé.", "L'accesso web è spento.", "Web アクセスはオフです。", "网页访问已关闭。", "O acesso web está desligado."}},
    {"web_low_memory", {"The web access does not run: not enough memory. It tries again.", "El acceso web no arranca: falta memoria. Se volverá a intentar.", "Der Webzugang läuft nicht: zu wenig Speicher. Neuer Versuch folgt.", "L'accès web ne démarre pas : mémoire insuffisante. Nouvel essai.", "L'accesso web non parte: poca memoria. Riproverà.", "Web アクセスは停止中：メモリ不足。再試行します。", "网页访问未运行：内存不足。稍后重试。", "O acesso web não arranca: sem memória. Vai tentar de novo."}},
    {"web_https_memory", {"HTTPS is off: not enough memory. HTTP works.", "HTTPS apagado: no hay memoria. HTTP funciona.", "HTTPS aus: zu wenig Speicher. HTTP läuft.", "HTTPS coupé : mémoire insuffisante. HTTP marche.", "HTTPS spento: poca memoria. HTTP funziona.", "HTTPS は停止：メモリ不足。HTTP は動作中。", "HTTPS 已关闭：内存不足。HTTP 可用。", "HTTPS desligado: sem memória. HTTP funciona."}},
    {"web_certificate", {"HTTPS is off: the certificate could not be made. HTTP works.", "HTTPS apagado: no se pudo crear el certificado. HTTP funciona.", "HTTPS aus: Zertifikat nicht erstellt. HTTP läuft.", "HTTPS coupé : certificat impossible à créer. HTTP marche.", "HTTPS spento: certificato non creato. HTTP funziona.", "HTTPS は停止：証明書を作れません。HTTP は動作中。", "HTTPS 已关闭：无法生成证书。HTTP 可用。", "HTTPS desligado: não foi possível criar o certificado. HTTP funciona."}},
    {"web_start_failed", {"A web server could not start. It tries again.", "Un servidor web no pudo arrancar. Se volverá a intentar.", "Ein Webserver konnte nicht starten. Neuer Versuch folgt.", "Un serveur web n'a pas démarré. Nouvel essai.", "Un server web non è partito. Riproverà.", "Web サーバーを起動できません。再試行します。", "网页服务器无法启动。稍后重试。", "Um servidor web não arrancou. Vai tentar de novo."}},
    {"web_address", {"Open in a browser:", "Abre en el navegador:", "Im Browser öffnen:", "Ouvrez dans un navigateur :", "Apri nel browser:", "ブラウザーで開く：", "在浏览器中打开：", "Abra no navegador:"}},
    {"web_no_address", {"The panel has no network address yet.", "El panel aún no tiene dirección de red.", "Das Panel hat noch keine Netzwerkadresse.", "Le panneau n'a pas encore d'adresse réseau.", "Il pannello non ha ancora un indirizzo di rete.", "まだネットワークアドレスがありません。", "面板尚无网络地址。", "O painel ainda não tem endereço de rede."}},
    {"web_fingerprint", {"Certificate SHA-256 (compare with the browser):", "SHA-256 del certificado (compáralo con el navegador):", "SHA-256 des Zertifikats (mit dem Browser vergleichen):", "SHA-256 du certificat (à comparer avec le navigateur) :", "SHA-256 del certificato (confronta col browser):", "証明書の SHA-256（ブラウザーと比較）：", "证书 SHA-256（与浏览器比对）：", "SHA-256 do certificado (compare com o navegador):"}},
    {"web_edit_hint", {"Off: the web pages only show. On: an administrator can change settings from a browser.", "Apagado: las páginas web solo muestran. Encendido: un administrador puede cambiar ajustes desde el navegador.", "Aus: die Webseiten zeigen nur an. Ein: ein Administrator kann im Browser Einstellungen ändern.", "Désactivé : les pages web affichent seulement. Activé : un administrateur peut régler depuis un navigateur.", "Spento: le pagine web mostrano soltanto. Attivo: un amministratore può cambiare le impostazioni dal browser.", "オフ：Web ページは表示のみ。オン：管理者がブラウザーから設定を変更できます。", "关闭：网页只能查看。开启：管理员可在浏览器中修改设置。", "Desligado: as páginas web só mostram. Ligado: um administrador pode alterar definições no navegador."}},
    {"account_button", {"Create account", "Crear cuenta", "Konto anlegen", "Créer un compte", "Crea account", "アカウント作成", "创建账户", "Criar conta"}},
    {"account_title", {"Administrator of this panel", "Administrador de este panel", "Administrator dieses Panels", "Administrateur de ce panneau", "Amministratore di questo pannello", "このパネルの管理者", "本面板的管理员", "Administrador deste painel"}},
    {"account_hint", {"Name: 3 to 32 of a-z 0-9 _ . - Password: 8 to 64 characters.", "Nombre: de 3 a 32 de a-z 0-9 _ . - Contraseña: de 8 a 64 caracteres.", "Name: 3 bis 32 aus a-z 0-9 _ . - Passwort: 8 bis 64 Zeichen.", "Nom : 3 à 32 parmi a-z 0-9 _ . - Mot de passe : 8 à 64 caractères.", "Nome: da 3 a 32 tra a-z 0-9 _ . - Password: da 8 a 64 caratteri.", "名前：a-z 0-9 _ . - の3〜32文字。パスワード：8〜64文字。", "名称：3 至 32 个 a-z 0-9 _ . - 字符。密码：8 至 64 个字符。", "Nome: 3 a 32 de a-z 0-9 _ . - Palavra-passe: 8 a 64 caracteres."}},
    {"account_create", {"Create", "Crear", "Anlegen", "Créer", "Crea", "作成", "创建", "Criar"}},
    {"account_bad_name", {"That name cannot be used.", "Ese nombre no vale.", "Dieser Name ist nicht zulässig.", "Ce nom n'est pas accepté.", "Questo nome non è valido.", "その名前は使えません。", "该名称不可用。", "Esse nome não pode ser usado."}},
    {"account_weak", {"The password is too short or too long.", "La contraseña es demasiado corta o larga.", "Das Passwort ist zu kurz oder zu lang.", "Le mot de passe est trop court ou trop long.", "La password è troppo corta o troppo lunga.", "パスワードが短すぎるか長すぎます。", "密码过短或过长。", "A palavra-passe é demasiado curta ou longa."}},
    {"account_done", {"Account created. The panel restarts.", "Cuenta creada. El panel se reinicia.", "Konto angelegt. Das Panel startet neu.", "Compte créé. Le panneau redémarre.", "Account creato. Il pannello si riavvia.", "作成しました。パネルを再起動します。", "账户已创建。面板即将重启。", "Conta criada. O painel reinicia."}},
    {"server_hint", {"Set the server up from the web page (turn its changes on with the Web button):", "Configura el servidor desde la web (activa sus cambios con el botón Web):", "Server über die Webseite einrichten (Änderungen mit der Taste Web einschalten):", "Configurez le serveur par la page web (activez ses changements avec le bouton Web) :", "Configura il server dalla pagina web (attiva le modifiche col pulsante Web):", "サーバーは Web ページで設定（Web ボタンで変更を有効に）：", "请在网页中设置服务器（用“网页”按钮开启修改）：", "Configure o servidor na página web (ligue as alterações com o botão Web):"}},
    {"net_button", {"Network", "Red", "Netzwerk", "Réseau", "Rete", "ネット", "网络", "Rede"}},
    {"net_title", {"Network settings", "Ajustes de red", "Netzwerkeinstellungen", "Réglages réseau", "Impostazioni di rete", "ネットワーク設定", "网络设置", "Definições de rede"}},
    {"net_sign_hint", {"Sign in as an administrator of this panel", "Entra como administrador de este panel", "Als Administrator dieses Panels anmelden", "Connectez-vous en administrateur de ce panneau", "Accedi come amministratore di questo pannello", "このパネルの管理者でサインイン", "请以本面板管理员身份登录", "Inicie sessão como administrador deste painel"}},
    {"net_user", {"User", "Usuario", "Benutzer", "Utilisateur", "Utente", "ユーザー", "用户", "Utilizador"}},
    {"net_password", {"Password", "Contraseña", "Passwort", "Mot de passe", "Password", "パスワード", "密码", "Palavra-passe"}},
    {"net_sign_in", {"Sign in", "Entrar", "Anmelden", "Se connecter", "Accedi", "サインイン", "登录", "Entrar"}},
    {"net_checking", {"Checking...", "Comprobando...", "Prüfen...", "Vérification...", "Verifica...", "確認中...", "正在检查...", "A verificar..."}},
    {"net_wrong", {"Wrong user or password", "Usuario o contraseña incorrectos", "Benutzer oder Passwort falsch", "Utilisateur ou mot de passe incorrect", "Utente o password errati", "ユーザーかパスワードが違います", "用户或密码错误", "Utilizador ou palavra-passe errados"}},
    {"net_locked", {"Too many attempts, wait", "Demasiados intentos, espera", "Zu viele Versuche, warten", "Trop d'essais, patientez", "Troppi tentativi, attendi", "試行が多すぎます。お待ちください", "尝试次数过多，请等待", "Demasiadas tentativas, aguarde"}},
    {"net_save", {"Save", "Guardar", "Speichern", "Enregistrer", "Salva", "保存", "保存", "Guardar"}},
    {"net_cable", {"Cable", "Cable", "Kabel", "Câble", "Cavo", "有線", "网线", "Cabo"}},
    {"net_dhcp", {"Automatic (DHCP)", "Automática (DHCP)", "Automatisch (DHCP)", "Automatique (DHCP)", "Automatico (DHCP)", "自動 (DHCP)", "自动 (DHCP)", "Automático (DHCP)"}},
    {"net_fixed", {"Fixed address", "Dirección fija", "Feste Adresse", "Adresse fixe", "Indirizzo fisso", "固定アドレス", "固定地址", "Endereço fixo"}},
    {"net_ssid", {"Network name", "Nombre de la red", "Netzwerkname", "Nom du réseau", "Nome della rete", "ネットワーク名", "网络名称", "Nome da rede"}},
    {"net_search", {"Search", "Buscar", "Suchen", "Chercher", "Cerca", "検索", "搜索", "Procurar"}},
    {"net_searching", {"Searching...", "Buscando...", "Suche läuft...", "Recherche...", "Ricerca...", "検索中...", "正在搜索...", "A procurar..."}},
    {"net_none", {"No networks found", "No se ha encontrado ninguna red", "Keine Netzwerke gefunden", "Aucun réseau trouvé", "Nessuna rete trovata", "ネットワークが見つかりません", "未找到网络", "Nenhuma rede encontrada"}},
    {"net_search_failed", {"The search is not available: type the name", "No se puede buscar: escribe el nombre", "Suche nicht möglich: Namen eintippen", "Recherche impossible : tapez le nom", "Ricerca non disponibile: scrivi il nome", "検索できません。名前を入力してください", "无法搜索：请输入名称", "Não é possível procurar: escreva o nome"}},
    {"net_key_hint", {"Empty keeps the saved password", "Vacía conserva la contraseña guardada", "Leer behält das gespeicherte Passwort", "Vide : le mot de passe enregistré est gardé", "Vuoto mantiene la password salvata", "空欄なら保存済みのパスワードを使用", "留空则保留已保存的密码", "Vazio mantém a palavra-passe guardada"}},
    {"net_address", {"Address", "Dirección", "Adresse", "Adresse", "Indirizzo", "アドレス", "地址", "Endereço"}},
    {"net_mask", {"Mask", "Máscara", "Maske", "Masque", "Maschera", "サブネットマスク", "子网掩码", "Máscara"}},
    {"net_gateway", {"Gateway", "Puerta de enlace", "Gateway", "Passerelle", "Gateway", "ゲートウェイ", "网关", "Gateway"}},
    {"net_dns", {"DNS", "DNS", "DNS", "DNS", "DNS", "DNS", "DNS", "DNS"}},
    {"net_now", {"Now", "Ahora", "Jetzt", "Actuellement", "Ora", "現在", "当前", "Agora"}},
    {"net_err_ssid", {"Write the name of the network", "Escribe el nombre de la red", "Netzwerknamen eingeben", "Saisissez le nom du réseau", "Scrivi il nome della rete", "ネットワーク名を入力してください", "请输入网络名称", "Escreva o nome da rede"}},
    {"net_err_key", {"The Wi-Fi password needs 8 characters or more", "La contraseña Wi-Fi necesita 8 caracteres o más", "Das WLAN-Passwort braucht mindestens 8 Zeichen", "Le mot de passe Wi-Fi exige 8 caractères ou plus", "La password Wi-Fi richiede almeno 8 caratteri", "Wi-Fi のパスワードは8文字以上です", "Wi-Fi 密码至少 8 个字符", "A palavra-passe Wi-Fi precisa de 8 ou mais caracteres"}},
    {"net_err_address", {"The address is not valid", "La dirección no es válida", "Die Adresse ist ungültig", "L'adresse n'est pas valide", "L'indirizzo non è valido", "アドレスが正しくありません", "地址无效", "O endereço não é válido"}},
    {"net_err_mask", {"The mask is not valid", "La máscara no es válida", "Die Maske ist ungültig", "Le masque n'est pas valide", "La maschera non è valida", "サブネットマスクが正しくありません", "子网掩码无效", "A máscara não é válida"}},
    {"net_err_gateway", {"The gateway is not valid or is in another network", "La puerta de enlace no es válida o está en otra red", "Gateway ungültig oder in einem anderen Netz", "Passerelle invalide ou dans un autre réseau", "Gateway non valido o in un'altra rete", "ゲートウェイが正しくないか、別のネットワークです", "网关无效或位于其他网段", "A gateway não é válida ou está noutra rede"}},
    {"net_err_dns", {"The DNS address is not valid", "La dirección DNS no es válida", "Die DNS-Adresse ist ungültig", "L'adresse DNS n'est pas valide", "L'indirizzo DNS non è valido", "DNS アドレスが正しくありません", "DNS 地址无效", "O endereço DNS não é válido"}},
    {"net_saving", {"Saving...", "Guardando...", "Wird gespeichert...", "Enregistrement...", "Salvataggio...", "保存中...", "正在保存...", "A guardar..."}},
    {"net_saved", {"Saved: the panel restarts", "Guardado: el panel se reinicia", "Gespeichert: Das Panel startet neu", "Enregistré : le panneau redémarre", "Salvato: il pannello si riavvia", "保存しました。再起動します", "已保存：面板将重启", "Guardado: o painel reinicia"}},
    {"net_failed", {"It could not be saved", "No se ha podido guardar", "Speichern fehlgeschlagen", "Échec de l'enregistrement", "Impossibile salvare", "保存できませんでした", "无法保存", "Não foi possível guardar"}},
    {"about_button", {"About", "Acerca de", "Info", "À propos", "Informazioni", "情報", "关于", "Acerca de"}},
    {"about_by", {"Made by", "Hecho por", "Entwickelt von", "Réalisé par", "Realizzato da", "開発", "开发者", "Feito por"}},
    {"about_third", {"Third-party", "De terceros", "Drittanbieter", "Tiers", "Terze parti", "サードパーティ", "第三方", "De terceiros"}},
    {"about_system", {"This panel", "Este panel", "Dieses Panel", "Ce panneau", "Questo pannello", "このパネル", "此面板", "Este painel"}},
    {"about_version", {"Version", "Versión", "Version", "Version", "Versione", "バージョン", "版本", "Versão"}},
    {"about_idf", {"ESP-IDF", "ESP-IDF", "ESP-IDF", "ESP-IDF", "ESP-IDF", "ESP-IDF", "ESP-IDF", "ESP-IDF"}},
    {"about_image", {"Program hash", "Hash del programa", "Programm-Hash", "Hash du programme", "Hash del programma", "プログラムのハッシュ", "程序哈希", "Hash do programa"}},
    {"about_key", {"Trusted key", "Clave de confianza", "Vertrauter Schlüssel", "Clé de confiance", "Chiave attendibile", "信頼する鍵", "信任密钥", "Chave de confiança"}},
    {"about_board", {"Board", "Placa", "Platine", "Carte", "Scheda", "基板", "开发板", "Placa"}},
    {"about_chip", {"Chip", "Chip", "Chip", "Puce", "Chip", "チップ", "芯片", "Chip"}},
    {"about_memory", {"Memory", "Memoria", "Speicher", "Mémoire", "Memoria", "メモリ", "内存", "Memória"}},
    {"about_mac", {"MAC address", "Dirección MAC", "MAC-Adresse", "Adresse MAC", "Indirizzo MAC", "MACアドレス", "MAC 地址", "Endereço MAC"}},
    {"about_address", {"Address", "Dirección", "Adresse", "Adresse", "Indirizzo", "アドレス", "地址", "Endereço"}},
    {"about_radio", {"Radio (ESP32-C6)", "Radio (ESP32-C6)", "Funk (ESP32-C6)", "Radio (ESP32-C6)", "Radio (ESP32-C6)", "無線 (ESP32-C6)", "无线 (ESP32-C6)", "Rádio (ESP32-C6)"}},
    {"about_uptime", {"Running for", "Encendido desde hace", "Laufzeit", "En marche depuis", "In funzione da", "稼働時間", "运行时间", "Em funcionamento há"}},
    {"back", {"Back", "Atrás", "Zurück", "Retour", "Indietro", "戻る", "返回", "Voltar"}},
    {"ota_title", {"Installing the new version", "Instalando la versión nueva", "Neue Version wird installiert", "Installation de la nouvelle version", "Installazione della nuova versione", "新しい版をインストール中", "正在安装新版本", "A instalar a nova versão"}},
    {"ota_verify", {"Checking what was received", "Comprobando lo recibido", "Empfangenes wird geprüft", "Vérification du fichier reçu", "Verifica di quanto ricevuto", "受信内容を確認中", "正在检查接收内容", "A verificar o que foi recebido"}},
    {"ota_restarting", {"Done: restarting", "Hecho: reiniciando", "Fertig: Neustart", "Terminé : redémarrage", "Fatto: riavvio", "完了：再起動します", "完成：正在重启", "Feito: a reiniciar"}},
    {"ota_failed", {"The update was not installed", "No se instaló la actualización", "Das Update wurde nicht installiert", "La mise à jour n'a pas été installée", "L'aggiornamento non è stato installato", "更新はインストールされませんでした", "更新未安装", "A atualização não foi instalada"}},
    {"ota_stalled", {"No progress for 90 seconds. The panel restarts with the version it has.", "Sin avance en 90 segundos. El panel se reinicia con la versión que tiene.", "90 Sekunden kein Fortschritt. Das Panel startet mit seiner Version neu.", "Aucune progression depuis 90 secondes. Le panneau redémarre avec sa version.", "Nessun avanzamento da 90 secondi. Il pannello si riavvia con la versione che ha.", "90秒間進行がありません。現在の版でパネルを再起動します。", "90 秒没有进展。面板将用现有版本重启。", "Sem avanço há 90 segundos. O painel reinicia com a versão que tem."}},
    {"ota_why_download", {"The download did not finish", "La descarga no terminó", "Der Download wurde nicht fertig", "Le téléchargement n'a pas abouti", "Il download non è terminato", "ダウンロードが完了しませんでした", "下载未完成", "A transferência não terminou"}},
    {"ota_why_refused", {"The file was refused by the checks", "El archivo no pasó las comprobaciones", "Die Datei hat die Prüfung nicht bestanden", "Le fichier a été refusé par les contrôles", "Il file non ha superato i controlli", "ファイルが検査で拒否されました", "文件未通过检查", "O ficheiro não passou nas verificações"}},
    {"ota_why_not_newer", {"There is no newer version", "No hay una versión más nueva", "Es gibt keine neuere Version", "Il n'y a pas de version plus récente", "Non c'è una versione più nuova", "新しい版はありません", "没有更新的版本", "Não há uma versão mais recente"}},
    {"ota_why_no_file", {"The release has no file for this panel", "La versión no trae archivo para este panel", "Die Version hat keine Datei für dieses Panel", "La version n'a pas de fichier pour ce panneau", "La versione non ha un file per questo pannello", "このパネル用のファイルがありません", "该版本没有适用于此面板的文件", "A versão não tem ficheiro para este painel"}},
    {"ota_why_write", {"The file could not be written", "No se pudo escribir el archivo", "Die Datei konnte nicht geschrieben werden", "Le fichier n'a pas pu être écrit", "Non è stato possibile scrivere il file", "ファイルを書き込めませんでした", "无法写入文件", "Não foi possível escrever o ficheiro"}},
    {"ota_why_other", {"The install ended with an error", "La instalación terminó con un error", "Die Installation endete mit einem Fehler", "L'installation a fini sur une erreur", "L'installazione è finita con un errore", "インストールはエラーで終了しました", "安装因错误结束", "A instalação terminou com um erro"}},
    {"update_button", {"Update", "Actualizar", "Update", "Mettre à jour", "Aggiorna", "更新", "更新", "Atualizar"}},
    {"confirm_update", {"Install the new version now?", "¿Instalar ahora la versión nueva?", "Neue Version jetzt installieren?", "Installer la nouvelle version ?", "Installare ora la nuova versione?", "新しい版を今インストールしますか？", "现在安装新版本吗？", "Instalar agora a nova versão?"}},
    {"splash_kind", {"Touch panel", "Panel táctil", "Touch-Panel", "Panneau tactile", "Pannello touch", "パネル", "面板", "Painel tátil"}},
    {"armed", {"ARMED", "ARMADO", "SCHARF", "ARMÉ", "ATTIVO", "警戒中", "已布防", "ARMADO"}},
    {"disarmed", {"DISARMED", "DESARMADO", "UNSCHARF", "DÉSARMÉ", "DISATTIVO", "解除中", "已撤防", "DESARMADO"}},
    {"arm", {"Arm", "Armar", "Scharf schalten", "Armer", "Attiva", "警戒する", "布防", "Armar"}},
    {"disarm", {"Disarm", "Desarmar", "Unscharf schalten", "Désarmer", "Disattiva", "解除する", "撤防", "Desarmar"}},
    {"confirm_arm", {"Arm the system?", "¿Armar el sistema?", "System scharf schalten?", "Armer le système ?", "Attivare il sistema?", "システムを警戒しますか？", "要布防系统吗？", "Armar o sistema?"}},
    {"confirm_disarm", {"Disarm the system?", "¿Desarmar el sistema?", "System unscharf schalten?", "Désarmer le système ?", "Disattivare il sistema?", "システムを解除しますか？", "要撤防系统吗？", "Desarmar o sistema?"}},
    {"pin_prompt", {"Type your PIN", "Escribe tu PIN", "PIN eingeben", "Saisissez votre code", "Digita il PIN", "PIN を入力", "请输入 PIN", "Escreva o seu PIN"}},
    {"pin_wrong", {"The PIN is not right", "El PIN no es correcto", "Die PIN ist falsch", "Le code n'est pas bon", "Il PIN non è corretto", "PIN が違います", "PIN 不正确", "O PIN não está certo"}},
    {"pin_locked", {"Too many wrong PINs: wait", "Demasiados PIN erróneos: espera", "Zu viele falsche PINs: warten", "Trop d'erreurs : patientez", "Troppi PIN errati: attendi", "PIN の誤りが多すぎます。お待ちください", "错误太多：请稍等", "Demasiados PIN errados: espere"}},
    {"pin_not_set", {"This panel's user has no PIN", "El usuario de este panel no tiene PIN", "Der Benutzer dieses Panels hat keine PIN", "L'utilisateur de ce panneau n'a pas de code", "L'utente di questo pannello non ha un PIN", "このパネルのユーザーには PIN がありません", "此面板的用户没有 PIN", "O utilizador deste painel não tem PIN"}},
    {"action_sending", {"Sending the order...", "Enviando la orden...", "Befehl wird gesendet ...", "Envoi de l'ordre ...", "Invio del comando...", "操作を実行中...", "执行该操作中...", "A enviar a ordem..."}},
    {"action_done", {"Order confirmed", "Orden confirmada", "Befehl bestätigt", "Ordre confirmé", "Comando confermato", "操作を実行しました", "已执行该操作", "Ordem confirmada"}},
    {"action_no_answer", {"No answer from the server: nothing was done", "El servidor no responde: no se hizo nada", "Server antwortet nicht: nichts ausgeführt", "Le serveur ne répond pas : rien n'a été fait", "Il server non risponde: nulla è stato fatto", "サーバーが応答しません。何も実行されていません", "服务器无响应：未执行任何操作", "O servidor não responde: nada foi feito"}},
    {"action_forbidden", {"The server refused this order", "El servidor rechazó la orden", "Der Server hat den Befehl abgelehnt", "Le serveur a refusé l'ordre", "Il server ha rifiutato il comando", "サーバーがこの操作を拒否しました", "服务器拒绝了该操作", "O servidor recusou a ordem"}},
    {"action_failed", {"The order could not be done", "No se pudo hacer la orden", "Der Befehl ließ sich nicht ausführen", "L'ordre n'a pas pu être exécuté", "Non è stato possibile eseguire il comando", "操作を実行できませんでした", "无法执行该操作", "Não foi possível fazer a ordem"}},
    {"pin_clear", {"Clear", "Borrar", "Löschen", "Effacer", "Cancella", "消去", "清除", "Apagar"}},
    {"yes", {"Yes", "Sí", "Ja", "Oui", "Sì", "はい", "是", "Sim"}},
    {"no", {"No", "No", "Nein", "Non", "No", "いいえ", "否", "Não"}},
    {"nodes", {"Nodes online", "Nodos conectados", "Knoten online", "Nœuds en ligne", "Nodi online", "オンラインのノード", "在线节点", "Nós ligados"}},
    {"alarms", {"Alarms", "Alarmas", "Alarme", "Alarmes", "Allarmi", "アラーム", "警报", "Alarmes"}},
    {"no_alarms", {"All quiet", "Todo en calma", "Alles ruhig", "Tout est calme", "Tutto tranquillo", "異常なし", "一切正常", "Tudo calmo"}},
    {"acknowledge", {"Acknowledge", "Reconocer", "Quittieren", "Acquitter", "Riconosci", "確認", "确认", "Reconhecer"}},
    {"acknowledge_all", {"Acknowledge all", "Reconocer todas", "Alle quittieren", "Tout acquitter", "Riconosci tutti", "すべて確認", "全部确认", "Reconhecer todos"}},
    {"confirm_ack", {"Acknowledge all the alarms?", "¿Reconocer todas las alarmas?", "Alle Alarme quittieren?", "Acquitter toutes les alarmes ?", "Riconoscere tutti gli allarmi?", "すべて確認しますか？", "全部确认吗？", "Reconhecer todos os alarmes?"}},
    {"link_not_configured", {"Not set up yet", "Sin configurar", "Noch nicht eingerichtet", "Pas encore configuré", "Non ancora configurato", "未設定", "尚未设置", "Ainda sem configurar"}},
    {"link_no_network", {"No network", "Sin red", "Kein Netzwerk", "Pas de réseau", "Nessuna rete", "ネットワークなし", "无网络", "Sem rede"}},
    {"link_connecting", {"Connecting to the server…", "Conectando con el servidor…", "Verbindung zum Server…", "Connexion au serveur…", "Connessione al server…", "サーバーに接続中…", "正在连接服务器…", "A ligar ao servidor…"}},
    {"link_stale", {"The server is not answering: this is old information", "El servidor no responde: esta información es antigua", "Der Server antwortet nicht: Daten sind veraltet", "Le serveur ne répond pas : informations anciennes", "Il server non risponde: informazioni vecchie", "サーバーが応答しません。古い情報です", "服务器无响应：此为旧信息", "O servidor não responde: esta informação é antiga"}},
    {"link_denied", {"The server refused this panel's login", "El servidor rechazó el usuario de este panel", "Der Server hat die Anmeldung dieses Panels abgelehnt", "Le serveur a refusé la connexion de ce panneau", "Il server ha rifiutato l'accesso di questo pannello", "サーバーがこのパネルのログインを拒否しました", "服务器拒绝了此面板的登录", "O servidor recusou o início de sessão deste painel"}},
    {"setup_hint", {"Touch Create account to set the panel up.", "Toca Crear cuenta para configurar el panel.", "Tippen Sie auf Konto anlegen, um das Panel einzurichten.", "Touchez Créer un compte pour configurer le panneau.", "Tocca Crea account per configurare il pannello.", "「アカウント作成」に触れてパネルを設定してください。", "请点按“创建账户”来设置面板。", "Toque em Criar conta para configurar o painel."}},
    {"voice_idle", {"Touch the microphone to talk", "Toca el micrófono para hablar", "Mikrofon antippen und sprechen", "Touchez le micro pour parler", "Tocca il microfono per parlare", "マイクに触れて話してください", "点按麦克风开始说话", "Toque no microfone para falar"}},
    {"voice_listening", {"Listening…", "Escuchando…", "Ich höre zu…", "J'écoute…", "Ti ascolto…", "聞いています…", "正在聆听…", "A ouvir…"}},
    {"voice_thinking", {"Thinking…", "Pensando…", "Ich überlege…", "Je réfléchis…", "Sto pensando…", "考えています…", "正在思考…", "A pensar…"}},
    {"voice_speaking", {"Speaking…", "Hablando…", "Ich spreche…", "Je parle…", "Sto parlando…", "話しています…", "正在回答…", "A falar…"}},
    {"voice_failed", {"I could not do that", "No he podido hacerlo", "Das konnte ich nicht", "Je n'ai pas pu le faire", "Non ci sono riuscito", "実行できませんでした", "我没能完成", "Não consegui fazê-lo"}},
    {"voice_off", {"Voice assistant is off", "El asistente de voz está apagado", "Sprachassistent ist aus", "L'assistant vocal est désactivé", "L'assistente vocale è spento", "音声アシスタントはオフです", "语音助手已关闭", "O assistente de voz está desligado"}},
    {"voice_challenge", {"Say this number:", "Di este número:", "Sag diese Zahl:", "Dites ce nombre :", "Di' questo numero:", "表示を話してください：", "请说出显示：", "Diga este número:"}},
    {"alarm_intrusion", {"Intrusion detected by the radars", "Intrusión detectada por los radares", "Einbruch von den Radaren erkannt", "Intrusion détectée par les radars", "Intrusione rilevata dai radar", "レーダーが侵入を検知", "雷达检测到入侵", "Intrusão detetada pelos radares"}},
    {"alarm_node_down", {"A field node is not answering", "Un nodo de campo no responde", "Ein Feldknoten antwortet nicht", "Un nœud de terrain ne répond pas", "Un nodo di campo non risponde", "フィールドノードが応答しません", "现场节点无响应", "Um nó de campo não responde"}},
    {"alarm_camera_down", {"A camera is not answering", "Una cámara no responde", "Eine Kamera antwortet nicht", "Une caméra ne répond pas", "Una telecamera non risponde", "カメラが応答しません", "摄像头无响应", "Uma câmara não responde"}},
    {"alarm_smoke", {"Smoke detected", "Humo detectado", "Rauch erkannt", "Fumée détectée", "Fumo rilevato", "煙を検知", "检测到烟雾", "Fumo detetado"}},
    {"alarm_co", {"Carbon monoxide detected", "Monóxido de carbono detectado", "Kohlenmonoxid erkannt", "Monoxyde de carbone détecté", "Monossido di carbonio rilevato", "一酸化炭素を検知", "检测到一氧化碳", "Monóxido de carbono detetado"}},
    {"alarm_gas", {"Gas detected", "Gas detectado", "Gas erkannt", "Gaz détecté", "Gas rilevato", "ガスを検知", "检测到燃气", "Gás detetado"}},
    {"alarm_water_leak", {"Water leak detected", "Inundación detectada", "Wasseraustritt erkannt", "Fuite d'eau détectée", "Perdita d'acqua rilevata", "水漏れを検知", "检测到漏水", "Fuga de água detetada"}},
    {"alarm_panic", {"Panic button pressed", "Botón de pánico pulsado", "Panikknopf gedrückt", "Bouton panique pressé", "Pulsante antipanico premuto", "パニックボタンが押されました", "按下了紧急按钮", "Botão de pânico premido"}},
    {"alarm_door_open", {"Door opened while armed", "Puerta abierta con el sistema armado", "Tür bei scharfem System geöffnet", "Porte ouverte système armé", "Porta aperta a sistema attivo", "警戒中にドアが開きました", "布防时门被打开", "Porta aberta com o sistema armado"}},
    {"alarm_window_open", {"Window opened while armed", "Ventana abierta con el sistema armado", "Fenster bei scharfem System geöffnet", "Fenêtre ouverte système armé", "Finestra aperta a sistema attivo", "警戒中に窓が開きました", "布防时窗被打开", "Janela aberta com o sistema armado"}},
    {"alarm_motion", {"Motion detected", "Movimiento detectado", "Bewegung erkannt", "Mouvement détecté", "Movimento rilevato", "動きを検知", "检测到移动", "Movimento detetado"}},
    {"alarm_tamper", {"A device was tampered with", "Un dispositivo ha sido manipulado", "Ein Gerät wurde manipuliert", "Un appareil a été forcé", "Un dispositivo è stato manomesso", "デバイスが改ざんされました", "设备被破坏", "Um dispositivo foi violado"}},
    {"alarm_alarm_locked_out", {"The alarm panel is locked out after wrong PINs", "La central de alarma está bloqueada tras PIN erróneos", "Die Alarmzentrale ist nach falschen PINs gesperrt", "La centrale d'alarme est verrouillée après de mauvais PIN", "La centrale d'allarme è bloccata dopo PIN errati", "警報盤が誤った PIN によりロックされています", "报警主机因 PIN 错误被锁定", "A central de alarme está bloqueada após PIN errados"}},
    {"alarm_alarm_offline", {"An alarm node stopped reporting", "Un nodo de alarma ha dejado de informar", "Ein Alarmknoten meldet sich nicht mehr", "Un nœud d'alarme a cessé de rapporter", "Un nodo d'allarme ha smesso di riferire", "警報ノードが報告しなくなりました", "报警节点停止上报", "Um nó de alarme deixou de reportar"}},
    {"alarm_alarm_sounding", {"The alarm is sounding", "La alarma está sonando", "Die Alarmanlage schlägt Alarm", "L'alarme sonne", "L'allarme sta suonando", "警報が鳴っています", "报警正在响", "O alarme está a soar"}},
    {"alarm_alarm_tamper", {"A zone of the alarm shows tamper (a cut or shorted wire)", "Una zona de la alarma indica sabotaje (cable cortado o en cortocircuito)", "Eine Zone der Alarmanlage meldet Sabotage (Draht durchtrennt oder kurzgeschlossen)", "Une zone de l'alarme signale un sabotage (fil coupé ou en court-circuit)", "Una zona dell'allarme segnala manomissione (filo tagliato o in cortocircuito)", "警報の区域で改ざんを検出（断線またはショート）", "报警防区显示被拆（线路被剪断或短路）", "Uma zona do alarme mostra violação (um fio cortado ou em curto-circuito)"}},
    {"alarm_duress_disarm", {"The system was disarmed with the duress PIN: somebody may be being forced", "El sistema se desarmó con el PIN de coacción: puede que alguien esté siendo obligado", "Das System wurde mit der Zwangs-PIN entschärft: Jemand wird möglicherweise gezwungen", "Le système a été désarmé avec le code de contrainte : quelqu'un est peut-être forcé", "Il sistema è stato disattivato con il PIN di coercizione: qualcuno potrebbe essere costretto", "脅迫用 PIN でシステムが解除されました。誰かが強要されているかもしれません", "系统是用胁迫 PIN 撤防的：可能有人被迫", "O sistema foi desarmado com o PIN de coação: alguém pode estar a ser obrigado"}},
    {"alarm_electrical_alarm", {"A meter of the electrical network reports an alarm", "Un contador de la red eléctrica avisa de una alarma", "Ein Zähler des Stromnetzes meldet einen Alarm", "Un compteur du réseau électrique signale une alarme", "Un contatore della rete elettrica segnala un allarme", "電力網の電力量計が警報を出しています", "电网的电表报告了告警", "Um contador da rede elétrica reporta um alarme"}},
    {"alarm_electrical_grid_lost", {"The grid supply is lost", "Se ha perdido el suministro de la red", "Die Netzversorgung ist ausgefallen", "L'alimentation du réseau est perdue", "L'alimentazione di rete è mancante", "系統からの電力供給が失われました", "电网供电已中断", "Perdeu-se o fornecimento da rede"}},
    {"alarm_electrical_offline", {"An electrical node stopped answering", "Un nodo eléctrico dejó de responder", "Ein Elektroknoten antwortet nicht mehr", "Un nœud électrique ne répond plus", "Un nodo elettrico non risponde più", "電気ノードが応答しなくなりました", "电气节点不再应答", "Um nó elétrico deixou de responder"}},
    {"alarm_electrical_switch_fault", {"A source switch of the electrical network has a fault and is left open", "Un conmutador de fuentes de la red eléctrica tiene una avería y queda abierto", "Ein Quellenumschalter des Stromnetzes hat einen Fehler und bleibt offen", "Un inverseur de sources du réseau électrique est en défaut et reste ouvert", "Un commutatore di sorgenti della rete elettrica è in guasto e resta aperto", "電源切替器に異常があり、開いたままです", "电网的电源切换开关发生故障并保持断开", "Um comutador de fonte da rede elétrica tem uma avaria e fica aberto"}},
    {"alarm_electrical_voltage", {"The mains voltage is out of range", "La tensión de red está fuera de rango", "Die Netzspannung liegt außerhalb des Bereichs", "La tension du secteur est hors plage", "La tensione di rete è fuori intervallo", "商用電源の電圧が範囲外です", "市电电压超出范围", "A tensão da rede está fora de gama"}},
    {"alarm_network_arp_conflict", {"Two machines answer for one address on the network", "Dos máquinas responden por una misma dirección de la red", "Zwei Rechner antworten für dieselbe Adresse im Netzwerk", "Deux machines répondent pour une même adresse du réseau", "Due macchine rispondono per lo stesso indirizzo di rete", "ネットワーク上で 1 つのアドレスに 2 台が応答しています", "网络上有两台机器响应同一个地址", "Duas máquinas respondem por um endereço na rede"}},
    {"alarm_network_degraded", {"The internet is slow or losing packets", "Internet va lento o pierde paquetes", "Das Internet ist langsam oder verliert Pakete", "Internet est lent ou perd des paquets", "Internet è lento o perde pacchetti", "インターネットが遅いかパケットが失われています", "互联网变慢或丢包", "A internet está lenta ou a perder pacotes"}},
    {"alarm_network_internet_down", {"The internet is down and the router still answers: the provider's side", "No hay internet y el router sigue respondiendo: es cosa del operador", "Das Internet ist ausgefallen und der Router antwortet noch: Seite des Anbieters", "Internet est coupé et le routeur répond encore : côté fournisseur", "Internet è caduto e il router risponde ancora: lato gestore", "インターネットが不通です（ルーターは応答）：プロバイダー側", "互联网中断，但路由器仍有响应：运营商一侧", "A internet está em baixo e o router ainda responde: do lado do operador"}},
    {"alarm_network_lan_down", {"The local network is down: the router does not answer", "La red local está caída: el router no responde", "Das lokale Netzwerk ist ausgefallen: der Router antwortet nicht", "Le réseau local est tombé : le routeur ne répond pas", "La rete locale è caduta: il router non risponde", "ローカルネットワークが停止：ルーターが応答しません", "本地网络中断：路由器没有响应", "A rede local está em baixo: o router não responde"}},
    {"alarm_network_offline", {"A network node stopped reporting", "Un nodo de red ha dejado de informar", "Ein Netzwerkknoten meldet sich nicht mehr", "Un nœud réseau ne rapporte plus", "Un nodo di rete ha smesso di riferire", "ネットワークノードが報告を停止しました", "网络节点停止上报", "Um nó de rede deixou de reportar"}},
    {"alarm_network_watched_online", {"A device you asked to watch has come onto the network", "Un dispositivo que pediste vigilar ha entrado en la red", "Ein Gerät, das Sie überwachen wollten, ist ins Netzwerk gekommen", "Un appareil que vous surveilliez est arrivé sur le réseau", "Un dispositivo che volevi sorvegliare è entrato in rete", "監視を依頼したデバイスがネットワークに参加しました", "您要求监视的设备已接入网络", "Um dispositivo que pediu para vigiar entrou na rede"}},
    {"alarm_solar_battery_alarm", {"A solar battery reports an alarm", "Una batería solar informa de una alarma", "Eine Solarbatterie meldet einen Alarm", "Une batterie solaire signale une alarme", "Una batteria solare segnala un allarme", "ソーラーバッテリーが警報を報告しています", "太阳能电池报告报警", "Uma bateria solar reporta um alarme"}},
    {"alarm_solar_battery_cold", {"A battery is charging while too cold", "Una batería se carga demasiado fría", "Eine Batterie lädt, obwohl sie zu kalt ist", "Une batterie se charge trop froide", "Una batteria si carica troppo fredda", "バッテリーが低温のまま充電中です", "电池在过冷时充电", "Uma bateria está a carregar demasiado fria"}},
    {"alarm_solar_battery_hot", {"A battery is too hot", "Una batería está demasiado caliente", "Eine Batterie ist zu heiß", "Une batterie est trop chaude", "Una batteria è troppo calda", "バッテリーが高温です", "电池温度过高", "Uma bateria está demasiado quente"}},
    {"alarm_solar_battery_low", {"The solar battery is low", "La batería solar está baja", "Die Solarbatterie ist schwach", "La batterie solaire est faible", "La batteria solare è scarica", "ソーラーバッテリーの残量が少なくなっています", "太阳能电池电量低", "A bateria solar está fraca"}},
    {"alarm_solar_battery_worn", {"A battery is worn out", "Una batería está desgastada", "Eine Batterie ist verschlissen", "Une batterie est usée", "Una batteria è usurata", "バッテリーが劣化しています", "电池已老化", "Uma bateria está gasta"}},
    {"alarm_solar_cells_unbalanced", {"The cells of a battery are unbalanced", "Las celdas de una batería están desequilibradas", "Die Zellen einer Batterie sind unausgeglichen", "Les cellules d'une batterie sont déséquilibrées", "Le celle di una batteria sono sbilanciate", "バッテリーのセルが不均衡です", "电池的电芯不平衡", "As células de uma bateria estão desequilibradas"}},
    {"alarm_solar_fault", {"A solar inverter reports a fault", "Un inversor solar informa de una avería", "Ein Solar-Wechselrichter meldet eine Störung", "Un onduleur solaire signale un défaut", "Un inverter solare segnala un guasto", "ソーラーインバーターが故障を報告しています", "太阳能逆变器报告故障", "Um inversor solar reporta uma avaria"}},
    {"alarm_solar_inverter_hot", {"An inverter is too hot", "Un inversor está demasiado caliente", "Ein Wechselrichter ist zu heiß", "Un onduleur est trop chaud", "Un inverter è troppo caldo", "インバーターが高温です", "逆变器温度过高", "Um inversor está demasiado quente"}},
    {"alarm_solar_offline", {"A solar device stopped answering", "Un equipo solar dejó de responder", "Ein Solargerät antwortet nicht mehr", "Un équipement solaire ne répond plus", "Un dispositivo solare non risponde più", "ソーラー機器が応答しなくなりました", "太阳能设备不再响应", "Um dispositivo solar deixou de responder"}},
    {"alarm_triggered", {"A device was triggered", "Un dispositivo se ha activado", "Ein Gerät wurde ausgelöst", "Un appareil s'est déclenché", "Un dispositivo si è attivato", "デバイスが作動しました", "设备被触发", "Um dispositivo foi disparado"}},
    {"alarm_alarm_unseen", {"A panel alarm was not looked at", "Una alarma del panel no se ha atendido", "Ein Panelalarm wurde nicht beachtet", "Une alarme du panneau n'a pas été vue", "Un allarme del pannello non è stato visto", "パネルの警報が確認されていません", "面板警报尚未处理", "Um alarme do painel não foi atendido"}},
    {"alarm_node_offline", {"A field node went silent", "Un nodo de campo ha dejado de hablar", "Ein Feldknoten ist verstummt", "Un nœud de terrain s'est tu", "Un nodo di campo ha smesso di parlare", "フィールドノードが応答しなくなりました", "一个现场节点已无响应", "Um nó de campo deixou de falar"}},
    {"alarm_opening_open", {"An opening is open", "Una abertura está abierta", "Eine Öffnung ist offen", "Une ouverture est ouverte", "Un'apertura è aperta", "開口部が開いています", "有出入口处于打开状态", "Uma abertura está aberta"}},
    {"alarm_panel_silent", {"The alarm panel went silent", "El panel de alarma ha dejado de responder", "Das Alarmpanel ist verstummt", "Le panneau d'alarme ne répond plus", "Il pannello d'allarme non risponde più", "警報パネルが応答しません", "报警面板已无响应", "O painel de alarme deixou de responder"}},
    {"alarm_zone_open", {"A zone is open", "Una zona está abierta", "Eine Zone ist offen", "Une zone est ouverte", "Una zona è aperta", "ゾーンが開いています", "有一个防区处于打开状态", "Uma zona está aberta"}},
    {"alarm_glass_break", {"Glass break detected", "Rotura de cristal detectada", "Glasbruch erkannt", "Bris de vitre détecté", "Rottura di vetro rilevata", "ガラス破損を検知", "检测到玻璃破碎", "Quebra de vidro detetada"}},
    {"alarm_vibration", {"Vibration detected", "Vibración detectada", "Erschütterung erkannt", "Vibration détectée", "Vibrazione rilevata", "振動を検知", "检测到震动", "Vibração detetada"}},
    {"alarm_alarm_zone_trouble", {"A zone of the alarm cannot be read: it is not guarding", "Una zona de la alarma no se puede leer: no está vigilando", "Eine Zone der Alarmanlage lässt sich nicht lesen: sie überwacht nicht", "Une zone de l'alarme ne peut pas être lue : elle ne surveille pas", "Una zona dell'allarme non si può leggere: non sta sorvegliando", "警報のゾーンを読み取れません。監視していません", "报警的一个防区无法读取：它没有在守护", "Uma zona do alarme não pode ser lida: não está a vigiar"}},
    {"alarm_low_battery", {"Low battery", "Batería baja", "Batterie schwach", "Batterie faible", "Batteria scarica", "電池残量低下", "电量低", "Bateria fraca"}},
    {"alarm_device_offline", {"A device stopped answering", "Un dispositivo dejó de responder", "Ein Gerät antwortet nicht mehr", "Un appareil ne répond plus", "Un dispositivo non risponde più", "デバイスが応答しなくなりました", "设备不再响应", "Um dispositivo deixou de responder"}},
    {"alarm_internet_down", {"The internet line is down", "La línea de internet está caída", "Die Internetverbindung ist unterbrochen", "La ligne internet est coupée", "La linea internet è caduta", "インターネット回線が切断されています", "互联网线路已中断", "A linha de internet está em baixo"}},
    {"alarm_network_new_device", {"A new device joined the network", "Un dispositivo nuevo entró en la red", "Ein neues Gerät ist im Netzwerk", "Un nouvel appareil est sur le réseau", "Un nuovo dispositivo è entrato in rete", "新しい機器がネットワークに参加しました", "有新设备加入网络", "Um dispositivo novo entrou na rede"}},
    {"alarm_network_port_opened", {"A port opened on a device", "Se abrió un puerto en un dispositivo", "Ein Port wurde an einem Gerät geöffnet", "Un port s'est ouvert sur un appareil", "Si è aperta una porta su un dispositivo", "機器のポートが開きました", "设备上打开了一个端口", "Abriu-se uma porta num dispositivo"}},
    {"energy_solar", {"Solar", "Sol", "Solar", "Solaire", "Solare", "太陽光", "光伏", "Solar"}},
    {"energy_house", {"House", "Casa", "Haus", "Maison", "Casa", "住宅", "住宅", "Casa"}},
    {"energy_battery", {"Battery", "Batería", "Batterie", "Batterie", "Batteria", "電池", "电池", "Bateria"}},
    {"energy_charging", {"charging", "cargando", "lädt", "charge", "in carica", "充電中", "充电中", "a carregar"}},
    {"energy_discharging", {"discharging", "descargando", "entlädt", "décharge", "in scarica", "放電中", "放电中", "a descarregar"}},
    {"energy_none", {"No solar equipment reports", "Ningún equipo solar informa", "Keine Solaranlage meldet sich", "Aucun équipement solaire ne répond", "Nessun impianto solare risponde", "太陽光設備からの報告なし", "没有光伏设备上报", "Nenhum equipamento solar reporta"}},
    {"node_paused", {"PAUSED", "EN PAUSA", "PAUSIERT", "EN PAUSE", "IN PAUSA", "一時停止中", "已暂停", "EM PAUSA"}},
    {"node_standby", {"STANDBY", "EN ESPERA", "STANDBY", "EN VEILLE", "STANDBY", "待機中", "待机中", "EM ESPERA"}},
    {"node_paused_hint", {"The server paused this panel. It resumes by itself.", "El servidor ha pausado este panel. Se reanuda solo.", "Der Server hat dieses Panel pausiert. Es läuft von selbst weiter.", "Le serveur a mis ce panneau en pause. Il reprend tout seul.", "Il server ha messo in pausa questo pannello. Riprende da solo.", "サーバーがこのパネルを一時停止しました。自動的に再開します。", "服务器已暂停此面板，将自动恢复。", "O servidor pôs este painel em pausa. Retoma sozinho."}},
    {"node_standby_hint", {"This panel is in standby: it stays connected and shows nothing until it is resumed from Studio.", "Este panel está en espera: sigue conectado y no muestra nada hasta que se reanude desde Studio.", "Dieses Panel ist im Standby: Es bleibt verbunden und zeigt nichts an, bis es in Studio fortgesetzt wird.", "Ce panneau est en veille : il reste connecté et n'affiche rien jusqu'à sa reprise depuis Studio.", "Questo pannello è in standby: resta connesso e non mostra nulla finché non viene ripreso da Studio.", "このパネルは待機中です。接続したまま、Studio から再開するまで何も表示しません。", "此面板处于待机状态：保持连接，在 Studio 中恢复前不显示任何内容。", "Este painel está em espera: continua ligado e não mostra nada até ser retomado a partir do Studio."}},
    {"node_identify", {"This panel is being identified from Studio", "Se está identificando este panel desde Studio", "Dieses Panel wird von Studio aus identifiziert", "Ce panneau est identifié depuis Studio", "Questo pannello viene identificato da Studio", "Studio からこのパネルを識別しています", "正在从 Studio 识别此面板", "Este painel está a ser identificado a partir do Studio"}},
    {"alarm_unknown", {"Alarm", "Alarma", "Alarm", "Alarme", "Allarme", "アラーム", "警报", "Alarme"}},
    {"pf_title", {"Before arming", "Antes de armar", "Vor dem Scharfschalten", "Avant d'armer", "Prima di attivare", "警戒する前に", "布防之前", "Antes de armar"}},
    {"pf_checking", {"Checking the house...", "Comprobando la casa...", "Das Haus wird geprüft ...", "Vérification de la maison ...", "Controllo della casa...", "家を確認中...", "正在检查住宅...", "A verificar a casa..."}},
    {"pf_clear", {"Everything is ready", "Todo está listo", "Alles ist bereit", "Tout est prêt", "Tutto è pronto", "準備はできています", "一切就绪", "Tudo está pronto"}},
    {"pf_node_offline", {"Node not answering", "Nodo sin respuesta", "Knoten antwortet nicht", "Nœud sans réponse", "Nodo non risponde", "ノードが応答しません", "节点无响应", "Nó sem resposta"}},
    {"pf_panel_silent", {"Alarm panel silent", "Panel de alarma en silencio", "Alarmpanel schweigt", "Panneau d'alarme muet", "Pannello d'allarme muto", "警報パネルが無応答", "报警面板无信号", "Painel de alarme em silêncio"}},
    {"pf_zone_open", {"Zone open", "Zona abierta", "Zone offen", "Zone ouverte", "Zona aperta", "ゾーンが開いています", "防区敞开", "Zona aberta"}},
    {"pf_camera_down", {"Camera not answering", "Cámara sin respuesta", "Kamera antwortet nicht", "Caméra sans réponse", "Telecamera non risponde", "カメラが応答しません", "摄像头无响应", "Câmara sem resposta"}},
    {"pf_opening_open", {"Door or window open", "Puerta o ventana abierta", "Tür oder Fenster offen", "Porte ou fenêtre ouverte", "Porta o finestra aperta", "ドアか窓が開いています", "门或窗未关", "Porta ou janela aberta"}},
    {"pf_device_offline", {"Device not answering", "Dispositivo sin respuesta", "Gerät antwortet nicht", "Appareil sans réponse", "Dispositivo non risponde", "機器が応答しません", "设备无响应", "Dispositivo sem resposta"}},
    {"pf_alarm_unseen", {"Alarm not seen yet", "Alarma sin ver", "Alarm noch nicht gesehen", "Alarme non vue", "Allarme non ancora visto", "未確認の警報", "警报尚未查看", "Alarme por ver"}},
    {"pf_other", {"Something to check", "Algo que revisar", "Bitte prüfen", "À vérifier", "Da controllare", "確認が必要です", "需要检查", "Algo a verificar"}},
    {"pf_more", {"and more...", "y más...", "und mehr ...", "et d'autres ...", "e altro...", "ほかにもあります...", "还有更多...", "e mais..."}},
    {"pf_arm_anyway", {"Arm anyway", "Armar igualmente", "Trotzdem scharf schalten", "Armer quand même", "Attiva comunque", "このまま警戒する", "仍然布防", "Armar mesmo assim"}},
    {"cd_exit", {"Leave the house", "Sal de la casa", "Haus verlassen", "Quittez la maison", "Esci di casa", "家から出てください", "请离开住宅", "Saia de casa"}},
    {"cd_entry", {"Disarm now", "Desarma ahora", "Jetzt unscharf schalten", "Désarmez maintenant", "Disattiva ora", "今すぐ解除してください", "请立即撤防", "Desarme agora"}},
    {"cam_open", {"Camera", "Cámara", "Kamera", "Caméra", "Telecamera", "カメラ", "摄像头", "Câmara"}},
    {"cam_close", {"Close", "Cerrar", "Schließen", "Fermer", "Chiudi", "閉じる", "关闭", "Fechar"}},
    {"cam_none", {"No picture", "Sin imagen", "Kein Bild", "Pas d'image", "Nessuna immagine", "画像がありません", "无画面", "Sem imagem"}},
    {"cam_wait", {"Loading the picture...", "Cargando la imagen...", "Bild wird geladen ...", "Chargement de l'image ...", "Caricamento dell'immagine...", "画像を読み込み中...", "正在加载画面...", "A carregar a imagem..."}},
    {"pw_battery", {"Battery", "Batería", "Akku", "Batterie", "Batteria", "バッテリー", "电池", "Bateria"}},
    {"pw_on_battery", {"on battery", "con batería", "im Akkubetrieb", "sur batterie", "a batteria", "バッテリー駆動", "电池供电", "com bateria"}},
    {"pw_low", {"low", "baja", "schwach", "faible", "scarica", "残量低下", "电量低", "fraca"}},
    {"pw_gauge", {"Battery gauge not answering", "El medidor de la batería no responde", "Akkumessung antwortet nicht", "La jauge de la batterie ne répond pas", "Il misuratore della batteria non risponde", "バッテリー残量計が応答しません", "电池电量计无响应", "O medidor da bateria não responde"}},
}};
// clang-format on

inline int language_index(std::string_view language) {
  for (std::size_t i = 0; i < kLanguages.size(); ++i) if (kLanguages[i] == language) return static_cast<int>(i);
  return 0;
}

// The language the screen can really draw: the Latin ones always, Japanese and Chinese only when the image has a font for them.
inline std::string_view effective_language(std::string_view language, bool has_cjk_font) {
  const int index = language_index(language);
  if ((index == 5 || index == 6) && !has_cjk_font) return "en";
  return kLanguages[static_cast<std::size_t>(index)];
}

// The text of a key in a language: the key's English text for a language it does not know, and the key itself for a key that does not exist.
inline std::string_view text(std::string_view language, std::string_view key) {
  for (const Row& row : kRows) {
    if (row.key != key) continue;
    const std::string_view wanted = row.text[static_cast<std::size_t>(language_index(language))];
    return wanted.empty() ? row.text[0] : wanted;
  }
  return key;
}

// The text of an alarm code the server sends: "alarm_<code>", or the generic "Alarm" for a code the table does not know.
inline std::string_view alarm_text(std::string_view language, std::string_view code) {
  for (const Row& row : kRows) {
    if (row.key.size() == code.size() + 6 && row.key.substr(0, 6) == "alarm_" && row.key.substr(6) == code) return text(language, row.key);
  }
  return text(language, "alarm_unknown");
}

}  // namespace armor::screen
