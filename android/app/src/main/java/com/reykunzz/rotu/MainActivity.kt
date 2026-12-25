package com.reykunzz.rotu

import android.content.Context
import android.content.Intent
import android.net.Uri
import android.os.Bundle
import android.provider.OpenableColumns
import android.widget.Toast
import androidx.activity.result.contract.ActivityResultContracts
import androidx.appcompat.app.AppCompatActivity
import com.reykunzz.rotu.databinding.ActivityMainBinding
import java.io.File
import kotlin.concurrent.thread

class MainActivity : AppCompatActivity() {

    private lateinit var binding: ActivityMainBinding
    private var selectedDiscUri: Uri? = null
    private val prefs by lazy { getSharedPreferences("rotu_prefs", Context.MODE_PRIVATE) }

    private val pickDiscLauncher = registerForActivityResult(
        ActivityResultContracts.OpenDocument()
    ) { uri: Uri? ->
        if (uri != null) {
            persistPermission(uri)
            val pickedName = getDisplayName(uri) ?: uri.lastPathSegment ?: "file"
            if (pickedName.endsWith(".dol", ignoreCase = true)) {
                prefs.edit().putString("dol_name", pickedName).apply()
                thread {
                    runCatching {
                        contentResolver.openInputStream(uri)?.use { input ->
                            File(filesDir, "main.dol").outputStream().use { input.copyTo(it) }
                        }
                    }
                }
            } else {
                selectedDiscUri = uri
                prefs.edit()
                    .putString("disc_uri", uri.toString())
                    .putString("disc_name", pickedName)
                    .apply()
            }
            inspectSelectedDisc(uri)
        }
    }

    private val pickModuleLauncher = registerForActivityResult(
        ActivityResultContracts.OpenDocument()
    ) { uri: Uri? ->
        if (uri != null) {
            persistPermission(uri)
            importRecompModule(uri)
        }
    }

    override fun onResume() {
        super.onResume()
        val logFile = File(filesDir, "rotu_boot.log")
        if (logFile.exists()) {
            val txt = runCatching { logFile.readText().trim() }.getOrNull()
            if (!txt.isNullOrEmpty()) {
                binding.tvRuntimeStatus.text = txt
                binding.tvRuntimeStatus.setOnClickListener {
                    val cm = getSystemService(android.content.Context.CLIPBOARD_SERVICE) as android.content.ClipboardManager
                    cm.setPrimaryClip(android.content.ClipData.newPlainText("RotuLog", binding.tvRuntimeStatus.text))
                    android.widget.Toast.makeText(this, "Log disalin!", android.widget.Toast.LENGTH_SHORT).show()
                }
                val parent = binding.tvRuntimeStatus.parent
                if (parent is android.widget.LinearLayout && parent.findViewWithTag<android.view.View>("btn_copy_log") == null) {
                    val btn = android.widget.Button(this).apply {
                        tag = "btn_copy_log"
                        text = "Salin Log"
                        setOnClickListener {
                            val cm = getSystemService(android.content.Context.CLIPBOARD_SERVICE) as android.content.ClipboardManager
                            cm.setPrimaryClip(android.content.ClipData.newPlainText("RotuLog", binding.tvRuntimeStatus.text))
                            android.widget.Toast.makeText(this@MainActivity, "Log disalin!", android.widget.Toast.LENGTH_SHORT).show()
                        }
                    }
                    val idx = parent.indexOfChild(binding.tvRuntimeStatus)
                    parent.addView(btn, idx + 1)
                }
            }
        }
    }

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        binding = ActivityMainBinding.inflate(layoutInflater)
        setContentView(binding.root)

        loadSettings()
        restoreSavedDisc()
        refreshRuntimeStatus()
        tryAutoLoadSavedModule()

        binding.btnSelectDisc.setOnClickListener {
            pickDiscLauncher.launch(arrayOf("*/*"))
        }

        binding.btnImportModule.setOnClickListener {
            pickModuleLauncher.launch(arrayOf("*/*"))
        }

        binding.cbWidescreen.setOnCheckedChangeListener { _, v ->
            prefs.edit().putBoolean("widescreen", v).apply()
        }
        binding.cbVulkan.setOnCheckedChangeListener { _, v ->
            prefs.edit().putBoolean("vulkan", v).apply()
        }
        binding.cbTouchControls.setOnCheckedChangeListener { _, v ->
            prefs.edit().putBoolean("touch", v).apply()
        }
        binding.cb60Fps.setOnCheckedChangeListener { _, v ->
            prefs.edit().putBoolean("fps60", v).apply()
        }

        binding.btnStartGame.setOnClickListener {
            val intent = Intent(this, GameActivity::class.java)
            selectedDiscUri?.let { intent.putExtra("disc_uri", it.toString()) }
            val modFile = File(filesDir, "modules/libGIQE78_recomp.so")
            if (modFile.exists()) {
                intent.putExtra("module_path", modFile.absolutePath)
            }
            startActivity(intent)
        }
    }

    private fun restoreSavedDisc() {
        val savedUriStr = prefs.getString("disc_uri", null)
        val savedDiscName = prefs.getString("disc_name", null)
        val dolFile = File(filesDir, "main.dol")
        val lines = mutableListOf<String>()
        if (!savedUriStr.isNullOrEmpty()) {
            selectedDiscUri = Uri.parse(savedUriStr)
            lines.add("Disc tersimpan: ${savedDiscName ?: savedUriStr}")
        }
        if (dolFile.exists()) {
            val savedDolName = prefs.getString("dol_name", "main.dol")
            lines.add("DOL tersimpan: $savedDolName (${dolFile.length() / 1024} KB)")
        }
        if (lines.isNotEmpty()) {
            binding.tvDiscStatus.text = lines.joinToString("\n")
        }
    }

    private fun loadSettings() {
        binding.cbWidescreen.isChecked = prefs.getBoolean("widescreen", true)
        binding.cbVulkan.isChecked = prefs.getBoolean("vulkan", true)
        binding.cbTouchControls.isChecked = prefs.getBoolean("touch", true)
        binding.cb60Fps.isChecked = prefs.getBoolean("fps60", true)
    }

    private fun persistPermission(uri: Uri) {
        try {
            contentResolver.takePersistableUriPermission(
                uri,
                Intent.FLAG_GRANT_READ_URI_PERMISSION
            )
        } catch (_: SecurityException) {
            // Session permission remains valid
        }
    }

    private fun refreshRuntimeStatus() {
        binding.tvRuntimeStatus.text = getRuntimeStatus()
    }

    private fun tryAutoLoadSavedModule() {
        val target = File(filesDir, "modules/libGIQE78_recomp.so")
        if (target.exists() && target.length() > 0) {
            val result = loadRecompModule(target.absolutePath)
            binding.tvModuleStatus.text = "Terpasang: ${target.name} (${target.length() / 1024} KB)\n$result"
            refreshRuntimeStatus()
        }
    }

    private fun importRecompModule(uri: Uri) {
        val name = getDisplayName(uri) ?: "libGIQE78_recomp.so"
        binding.tvModuleStatus.text = "Mengimpor $name..."

        thread {
            try {
                val modDir = File(filesDir, "modules").apply { mkdirs() }
                val dest = File(modDir, "libGIQE78_recomp.so")
                contentResolver.openInputStream(uri)?.use { input ->
                    dest.outputStream().use { output ->
                        input.copyTo(output)
                    }
                } ?: throw IllegalStateException("Tidak bisa membuka stream file")

                dest.setReadable(true, true)
                dest.setExecutable(true, true)

                val loadResult = loadRecompModule(dest.absolutePath)
                runOnUiThread {
                    binding.tvModuleStatus.text = "Terpasang: $name (${dest.length() / 1024} KB)\n$loadResult"
                    refreshRuntimeStatus()
                }
            } catch (e: Exception) {
                runOnUiThread {
                    binding.tvModuleStatus.text = "Gagal impor modul: ${e.message}"
                }
            }
        }
    }

    private fun inspectSelectedDisc(uri: Uri) {
        val fileName = getDisplayName(uri) ?: uri.lastPathSegment ?: "file"
        val sizeText = getDisplaySize(uri)?.let { "${it / (1024 * 1024)} MB" } ?: "?"
        binding.tvDiscStatus.text = "File: $fileName ($sizeText)\nMemeriksa..."

        thread {
            val statusText = if (fileName.endsWith(".dol", ignoreCase = true)) {
                val sha1 = DiscVerifier.computeSha1(this, uri)
                val region = DiscVerifier.identifyMainDol(sha1)
                if (region != null) {
                    "File: $fileName\nSHA-1 COCOK: $region main.dol"
                } else {
                    "File: $fileName\nSHA-1: ${sha1 ?: "gagal dibaca"}\n(Tidak cocok dengan US/EU/JP retail)"
                }
            } else {
                "File: $fileName ($sizeText)\n${DiscVerifier.inspectDiscHeader(this, uri)}"
            }

            runOnUiThread {
                binding.tvDiscStatus.text = statusText
            }
        }
    }

    private fun getDisplayName(uri: Uri): String? {
        contentResolver.query(uri, arrayOf(OpenableColumns.DISPLAY_NAME), null, null, null)?.use { c ->
            if (c.moveToFirst()) return c.getString(0)
        }
        return null
    }

    private fun getDisplaySize(uri: Uri): Long? {
        contentResolver.query(uri, arrayOf(OpenableColumns.SIZE), null, null, null)?.use { c ->
            if (c.moveToFirst() && !c.isNull(0)) return c.getLong(0)
        }
        return null
    }

    private external fun getRuntimeStatus(): String
    private external fun loadRecompModule(path: String): String
    private external fun isRecompReady(): Boolean

    companion object {
        init {
            System.loadLibrary("rotu_launcher")
        }
    }
}
