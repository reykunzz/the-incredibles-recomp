package com.reykunzz.rotu

import android.content.Intent
import android.net.Uri
import android.os.Bundle
import android.provider.OpenableColumns
import android.widget.Toast
import androidx.activity.result.contract.ActivityResultContracts
import androidx.appcompat.app.AppCompatActivity
import com.reykunzz.rotu.databinding.ActivityMainBinding
import kotlin.concurrent.thread

class MainActivity : AppCompatActivity() {

    private lateinit var binding: ActivityMainBinding
    private var selectedUri: Uri? = null

    private val pickDiscLauncher = registerForActivityResult(
        ActivityResultContracts.OpenDocument()
    ) { uri: Uri? ->
        if (uri != null) {
            try {
                contentResolver.takePersistableUriPermission(
                    uri,
                    Intent.FLAG_GRANT_READ_URI_PERMISSION
                )
            } catch (_: SecurityException) {
                // Temporary read permission is still valid for this session
            }
            selectedUri = uri
            inspectSelectedFile(uri)
        }
    }

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        binding = ActivityMainBinding.inflate(layoutInflater)
        setContentView(binding.root)

        binding.tvRuntimeStatus.text = getRuntimeStatus()

        binding.btnSelectDisc.setOnClickListener {
            pickDiscLauncher.launch(arrayOf("*/*"))
        }

        binding.btnStartGame.setOnClickListener {
            if (selectedUri == null) {
                Toast.makeText(this, "Pilih disc (.rvz / .iso) atau main.dol dulu.", Toast.LENGTH_SHORT).show()
                return@setOnClickListener
            }
            if (!isRecompReady()) {
                Toast.makeText(
                    this,
                    "Launcher siap. Modul recomp GIQE78 belum ditautkan.",
                    Toast.LENGTH_LONG
                ).show()
            }
        }
    }

    private fun inspectSelectedFile(uri: Uri) {
        val fileName = getDisplayName(uri) ?: uri.lastPathSegment ?: "file"
        binding.tvDiscStatus.text = "File: $fileName\nMemeriksa file..."

        thread {
            val isDol = fileName.endsWith(".dol", ignoreCase = true)
            val statusText = if (isDol) {
                val sha1 = DiscVerifier.computeSha1(this, uri)
                val region = DiscVerifier.identifyMainDol(sha1)
                if (region != null) {
                    "File: $fileName\nSHA-1 COCOK: $region main.dol"
                } else {
                    "File: $fileName\nSHA-1: ${sha1 ?: "gagal dibaca"}\n(Tidak cocok dengan US/EU/JP retail)"
                }
            } else {
                "File: $fileName\nFormat disc dipilih. Ekstraksi otomatis RVZ akan aktif setelah modul importer terintegrasi."
            }

            runOnUiThread {
                binding.tvDiscStatus.text = statusText
            }
        }
    }

    private fun getDisplayName(uri: Uri): String? {
        contentResolver.query(uri, arrayOf(OpenableColumns.DISPLAY_NAME), null, null, null)?.use { c ->
            if (c.moveToFirst()) {
                return c.getString(0)
            }
        }
        return null
    }

    private external fun getRuntimeStatus(): String
    private external fun isRecompReady(): Boolean

    companion object {
        init {
            System.loadLibrary("rotu_launcher")
        }
    }
}
