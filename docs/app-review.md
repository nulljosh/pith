# App Review notes: Pith on iPhone and iPad

What App Review was sent on 28 December 2026, for version 17.0.0, after it asked for more information (guideline 2.1). The same text is in the Notes field in App Store Connect. Keep it in step with the app.

The recording is made on GitHub by the `walkthrough` workflow (on the branch of that name), in the iOS Simulator. Apple asked for one from a physical device, and the notes say plainly that this one is not. If they ask again, record it on a real iPhone.

After answering, the rejected item has to be marked as resolved before the version can be sent again: `asc review items update --id ITEM_ID --resolved true`, then `asc review submissions-submit`.

---

Screen recording: attached. It was recorded in the iOS Simulator (iPhone 17 Pro, iOS 26.2), not on a physical device. If you need one from a physical device, please tell us and we will make it. It starts at launch and shows the usual flow: choosing a text file and a picture, packing them, sharing a result, unpacking a .pith file back to the original, and clearing the list. There is no account, sign-in, account deletion, user-generated content or paid content, so none of those appear.

Purpose and audience: Pith makes files smaller without losing anything. It is for people who want to store or send text, documents, pictures or uncompressed audio in less space and get exactly the same file back. A packed file unpacks byte for byte.

How to use it: no setup, login or sample files are needed. Open the app, tap Choose Files and pick any file or folder. The result is saved in the Files app under On My iPhone, Pith. Tap the share button to send it. Choose a .pith file the same way to unpack it. Smallest trades speed for a slightly smaller result.

External services: none. All work happens on the device. The app makes no network connections and has no analytics, advertising, sign-in, payment, data provider or AI service, and no third-party SDKs.

Regional differences: none. The app works the same everywhere.

Regulated industry or protected third-party material: none. The compression code is our own.

In-App Purchase: none. The app has nothing to buy.
