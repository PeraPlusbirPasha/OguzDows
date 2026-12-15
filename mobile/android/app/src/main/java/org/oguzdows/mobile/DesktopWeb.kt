package org.oguzdows.mobile

import android.annotation.SuppressLint
import android.content.Context
import android.graphics.Color
import android.net.Uri
import android.webkit.PermissionRequest
import android.webkit.ValueCallback
import android.webkit.WebChromeClient
import android.webkit.WebResourceRequest
import android.webkit.WebResourceResponse
import android.webkit.WebSettings
import android.webkit.WebView
import androidx.webkit.WebViewAssetLoader
import androidx.webkit.WebViewClientCompat
import androidx.webkit.WebViewCompat
import androidx.webkit.WebViewFeature
import java.io.ByteArrayInputStream
import java.nio.charset.StandardCharsets
import java.util.Collections

/** Bundled offline OğuzDows module host for a desktop window, same origin and bridge limits as the phone app. */
object DesktopWeb {
    @SuppressLint("SetJavaScriptEnabled")
    fun create(context: Context, screen: String, displayId: Int, wallpaper: Int, onBrightness: (Int) -> Unit): WebView {
        val webView = WebView(context)
        webView.setBackgroundColor(Color.parseColor("#101F24"))
        val settings = webView.settings
        settings.javaScriptEnabled = true; settings.domStorageEnabled = true
        settings.allowFileAccess = false; settings.allowContentAccess = true
        settings.allowFileAccessFromFileURLs = false; settings.allowUniversalAccessFromFileURLs = false
        settings.mixedContentMode = WebSettings.MIXED_CONTENT_NEVER_ALLOW
        settings.javaScriptCanOpenWindowsAutomatically = false; settings.setSupportMultipleWindows(false)
        settings.mediaPlaybackRequiresUserGesture = true
        WebView.setWebContentsDebuggingEnabled(false)
        val assets = WebViewAssetLoader.Builder()
            .addPathHandler("/", WebViewAssetLoader.AssetsPathHandler(context)).build()
        webView.webViewClient = object : WebViewClientCompat() {
            override fun shouldInterceptRequest(view: WebView, request: WebResourceRequest): WebResourceResponse? {
                val url = request.url
                if (HomeActivity.isLocal(url) && request.method == "GET") {
                    if (url.path == "/api/rifki/status")
                        return response("application/json", "{\"enabled\":false,\"tools\":false,\"message\":\"Yerel rehber; model bağlı değil.\"}")
                    val result = assets.shouldInterceptRequest(url)
                    if (result != null) {
                        if (result.mimeType == "text/html") {
                            val headers = HashMap<String, String>()
                            result.responseHeaders?.let { headers.putAll(it) }
                            headers["Content-Security-Policy"] = "default-src 'none'; script-src 'self'; style-src 'self' 'unsafe-inline'; img-src 'self' blob: data:; font-src 'self'; media-src 'self' blob: data:; connect-src 'self'; frame-src 'none'; object-src 'none'; base-uri 'none'; form-action 'none'"
                            headers["X-Content-Type-Options"] = "nosniff"
                            result.responseHeaders = headers
                        }
                        return result
                    }
                    return response("text/plain", "Not found", 404)
                }
                return response("text/plain", "Bundled UI has no network access", 403)
            }
            override fun shouldOverrideUrlLoading(view: WebView, request: WebResourceRequest): Boolean = true
        }
        webView.webChromeClient = object : WebChromeClient() {
            override fun onPermissionRequest(request: PermissionRequest) { request.deny() }
            override fun onGeolocationPermissionsShowPrompt(origin: String, callback: android.webkit.GeolocationPermissions.Callback) { callback.invoke(origin, false, false) }
            override fun onShowFileChooser(view: WebView, callback: ValueCallback<Array<Uri>>, params: FileChooserParams): Boolean {
                DesktopHost.pickFile(params.mode == FileChooserParams.MODE_OPEN_MULTIPLE) { uris ->
                    callback.onReceiveValue(uris?.takeIf { it.isNotEmpty() }?.toTypedArray())
                }
                return true
            }
        }
        if (WebViewFeature.isFeatureSupported(WebViewFeature.WEB_MESSAGE_LISTENER)) {
            val bridge = DesktopBridge(context, displayId, onBrightness)
            WebViewCompat.addWebMessageListener(webView, "OguzPlatform", Collections.singleton(HomeActivity.ORIGIN)) { _, message, sourceOrigin, isMainFrame, proxy ->
                if (!isMainFrame || sourceOrigin.toString() != HomeActivity.ORIGIN) return@addWebMessageListener
                if (message.type != androidx.webkit.WebMessageCompat.TYPE_STRING) return@addWebMessageListener
                bridge.receive(message.data, proxy)
            }
        }
        val route = DesktopRules.route(screen)
        webView.loadUrl(
            HomeActivity.ORIGIN + "/index.html?nativeTheme=dark&nativeAccent=" + ShellStyles.webAccent(wallpaper) + "#/" + route
        )
        return webView
    }

    private fun response(mime: String, body: String, code: Int = 200): WebResourceResponse {
        val result = WebResourceResponse(mime, "UTF-8", ByteArrayInputStream(body.toByteArray(StandardCharsets.UTF_8)))
        result.setStatusCodeAndReasonPhrase(code, if (code == 200) "OK" else "Blocked")
        result.responseHeaders = Collections.singletonMap("Cache-Control", "no-store")
        return result
    }
}
