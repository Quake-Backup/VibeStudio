#include "core/compiler_registry.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>

#include <QStandardPaths>

#include <chrono>
#include <cstdlib>
#include <iostream>
#include <thread>

namespace {

int fail(const char* message)
{
	std::cerr << message << "\n";
	return EXIT_FAILURE;
}

bool touchFile(const QString& path)
{
	QFile file(path);
	if (!file.open(QIODevice::WriteOnly)) {
		return false;
	}
	file.write("tool");
	return true;
}

QString platformExecutableName(const QString& baseName)
{
#if defined(Q_OS_WIN)
	return QStringLiteral("%1.exe").arg(baseName);
#else
	return baseName;
#endif
}

const slopstudio::CompilerToolDescriptor* descriptorById(const QVector<slopstudio::CompilerToolDescriptor>& descriptors, const QString& id)
{
	for (const slopstudio::CompilerToolDescriptor& descriptor : descriptors) {
		if (descriptor.id == id) {
			return &descriptor;
		}
	}
	return nullptr;
}

const slopstudio::CompilerToolDiscovery* discoveryById(const QVector<slopstudio::CompilerToolDiscovery>& discoveries, const QString& id)
{
	for (const slopstudio::CompilerToolDiscovery& discovery : discoveries) {
		if (discovery.descriptor.id == id) {
			return &discovery;
		}
	}
	return nullptr;
}

} // namespace

int main(int argc, char** argv)
{
	QCoreApplication app(argc, argv);
	const QStringList appArgs = QCoreApplication::arguments();
	// ZDBSP supports "-V/--version" (external/compilers/zdbsp/main.cpp) and SlopMap3 "--version";
	// this stand-in answers SlopMap3's probe without a version banner.
	if (appArgs.contains(QStringLiteral("-V"))) {
		std::cout << "ZDBSP 1.19 (fake build)\n";
		return EXIT_SUCCESS;
	}
	if (appArgs.contains(QStringLiteral("-help")) || appArgs.contains(QStringLiteral("--version"))) {
		// A QuakeC compiler that took the probe for a compile would build the progs.src in its
		// working folder; this stand-in does, so a probe run in the caller's folder shows.
		if (QFileInfo::exists(QStringLiteral("progs.src"))) {
			touchFile(QStringLiteral("progs.dat"));
		}
		if (qEnvironmentVariableIsSet("SLOPSTUDIO_FAKE_QCC_DELAY_MS")) {
			// A wrapper that starts a virtual machine first (WSL) answers late.
			std::this_thread::sleep_for(std::chrono::milliseconds(qEnvironmentVariableIntValue("SLOPSTUDIO_FAKE_QCC_DELAY_MS")));
		}
		if (qEnvironmentVariable("SLOPSTUDIO_FAKE_QCC_BANNER") == QLatin1String("real")) {
			// What a real FTEQCC answered (a Linux build of 2026-10-05 run through WSL, 2026-11-26).
			std::cout << "FTEQCC: Oct  5 2026\n";
			return EXIT_SUCCESS;
		}
		if (qEnvironmentVariableIsSet("SLOPSTUDIO_FAKE_QCC_BANNER")) {
			// FTEQCC's --version (engine/qclib/qccmain.c, QCC_VersionString): no dotted number.
			std::cout << "FTEQCC: 6363 (Jul 20 2024)\n";
			return EXIT_SUCCESS;
		}
		std::cout << "this fake tool prints no version information\n";
		return EXIT_SUCCESS;
	}

	const QVector<slopstudio::CompilerToolDescriptor> descriptors = slopstudio::compilerToolDescriptors();
	if (descriptors.size() < 9) {
		return fail("Expected compiler descriptors for imported tools.");
	}

	const slopstudio::CompilerToolDescriptor* qbsp = descriptorById(descriptors, QStringLiteral("slopmap2-bsp"));
	const slopstudio::CompilerToolDescriptor* bspinfo = descriptorById(descriptors, QStringLiteral("slopmap2-bspinfo"));
	const slopstudio::CompilerToolDescriptor* bsputil = descriptorById(descriptors, QStringLiteral("slopmap2-bsputil"));
	const slopstudio::CompilerToolDescriptor* lightpreview = descriptorById(descriptors, QStringLiteral("slopmap2-hub"));
	const slopstudio::CompilerToolDescriptor* zdbsp = descriptorById(descriptors, QStringLiteral("zdbsp"));
	if (!qbsp || !bspinfo || !bsputil || !lightpreview || !zdbsp) {
		return fail("Expected first-class SlopMap2 helper descriptors.");
	}
	// SlopMap2, like ericw-tools, has no --version: an unknown option prints help and still exits 0, and
	// "bspinfo --help" would try to open "--help.bsp". Probing with no arguments is the honest form.
	if (!qbsp->versionProbeArguments.isEmpty() || !qbsp->versionProbeSupported) {
		return fail("Expected the SlopMap2 bsp probe to run with no arguments.");
	}
	if (!bspinfo->versionProbeArguments.isEmpty() || !bspinfo->versionProbeSupported) {
		return fail("Expected the bspinfo probe to stop passing --help.");
	}
	if (!bsputil->versionProbeArguments.isEmpty() || !bsputil->versionProbeSupported) {
		return fail("Expected the bsputil probe to stop passing --help.");
	}
	if (zdbsp->versionProbeArguments != QStringList{QStringLiteral("-V")}) {
		return fail("Expected ZDBSP to be probed with its real version flag.");
	}
	if (!bspinfo->capabilityFlags.contains(QStringLiteral("upstream-issue-225"))
		|| !bspinfo->capabilityFlags.contains(QStringLiteral("upstream-issue-289"))) {
		return fail("Expected bspinfo issue capabilities.");
	}
	if (!bsputil->capabilityFlags.contains(QStringLiteral("argument-parser-risk"))
		|| !bsputil->capabilityFlags.contains(QStringLiteral("upstream-issue-435"))
		|| bsputil->readinessWarnings.isEmpty()) {
		return fail("Expected bsputil argument parsing readiness warning.");
	}
	if (!lightpreview->capabilityFlags.contains(QStringLiteral("platform-launch-constraints"))
		|| !lightpreview->capabilityFlags.contains(QStringLiteral("gui-helper"))
		|| lightpreview->versionProbeSupported
		|| lightpreview->readinessWarnings.isEmpty()
		|| !lightpreview->executableNames.join(QLatin1Char(' ')).contains(QStringLiteral("slopmap2-hub"))) {
		return fail("Expected hub launch readiness metadata without an unsafe probe.");
	}
	if (!lightpreview->capabilityFlags.contains(QStringLiteral("isolated-preview-workspace"))
		|| !lightpreview->capabilityFlags.contains(QStringLiteral("upstream-issue-480"))) {
		return fail("Expected fixed preview isolation alongside the retained platform constraint.");
	}
	for (const auto& descriptor : descriptors) {
		if (descriptor.integrationId != QStringLiteral("slopmap2")) { continue; }
		for (const QString& name : descriptor.executableNames) {
			if (!name.startsWith(QStringLiteral("slopmap2-")) && !name.startsWith(QStringLiteral("vibemap2-")) && !name.startsWith(QStringLiteral("vmt-"))) {
				return fail("Expected every SlopMap2 binary to avoid generic-name conflicts (#335).");
			}
		}
		for (int retired : {167, 173, 335, 400, 401, 416, 422, 437, 444, 451, 463, 470, 475, 483, 485}) {
			if (descriptor.capabilityFlags.contains(QStringLiteral("upstream-issue-%1").arg(retired))) {
				return fail("Expected no stale upstream-issue capability flag for a retired SlopMap2 report.");
			}
		}
	}
	// The pre-rename VibeyMapTools binaries stay discoverable; stock ericw-tools names do not.
	if (!qbsp->executableNames.join(QLatin1Char(' ')).contains(QStringLiteral("vmt-bsp"))
		|| qbsp->executableNames.join(QLatin1Char(' ')).contains(QStringLiteral("qbsp"))) {
		return fail("Expected SlopMap2 bsp to look for slopmap2-bsp and vmt-bsp only.");
	}

	QTemporaryDir tempDir;
	if (!tempDir.isValid()) {
		return fail("Expected temporary workspace.");
	}
	QDir root(tempDir.path());
	// SlopMap2 builds each tool under build/src/<tool directory>.
	if (!root.mkpath(QStringLiteral("external/compilers/slopmap2/build/src/qbsp")) || !root.mkpath(QStringLiteral("external/compilers/slopmap2/build/src/bspinfo"))) {
		return fail("Expected fake compiler build directory.");
	}

	const QString qbspName = platformExecutableName(QStringLiteral("slopmap2-bsp"));
	if (!touchFile(root.filePath(QStringLiteral("external/compilers/slopmap2/build/src/qbsp/%1").arg(qbspName)))) {
		return fail("Expected fake slopmap2-bsp executable.");
	}
	const QString bspinfoName = platformExecutableName(QStringLiteral("slopmap2-bspinfo"));
	const QString fakeBspinfoPath = root.filePath(QStringLiteral("external/compilers/slopmap2/build/src/bspinfo/%1").arg(bspinfoName));
	if (!touchFile(fakeBspinfoPath)) {
		return fail("Expected fake bspinfo executable.");
	}

	slopstudio::CompilerRegistryOptions discoveryOptions;
	discoveryOptions.workspaceRootPath = tempDir.path();
	discoveryOptions.probeVersions = false;
	const slopstudio::CompilerRegistrySummary summary = slopstudio::discoverCompilerTools(discoveryOptions);
	if (summary.tools.size() != descriptors.size()) {
		return fail("Expected one discovery result per descriptor.");
	}
	if (summary.sourceAvailableCount < 6 || summary.executableAvailableCount < 2) {
		return fail("Expected fake SlopMap2 source and helper executable discovery.");
	}
	if (summary.overallState() != slopstudio::OperationState::Warning) {
		return fail("Expected partial compiler discovery to warn.");
	}
	if (!slopstudio::compilerRegistrySummaryText(summary).contains(QStringLiteral("SlopMap2 bsp"))) {
		return fail("Expected registry text to include SlopMap2 bsp.");
	}
	const slopstudio::CompilerToolDiscovery* bspinfoDiscovery = discoveryById(summary.tools, QStringLiteral("slopmap2-bspinfo"));
	if (!bspinfoDiscovery
		|| !bspinfoDiscovery->executableAvailable
		|| bspinfoDiscovery->executablePath != QDir::cleanPath(fakeBspinfoPath)
		|| bspinfoDiscovery->versionProbeOutcome != slopstudio::CompilerVersionProbeOutcome::NotAttempted
		|| !bspinfoDiscovery->warnings.join('\n').contains(QStringLiteral("operation-level bspinfo diagnostics"))) {
		return fail("Expected fake bspinfo helper discovery with readiness warning.");
	}
	slopstudio::CompilerToolDescriptor slopmap3;
	if (!slopstudio::compilerToolDescriptorForId(QStringLiteral("slopmap3"), &slopmap3) || !slopmap3.capabilityFlags.contains(QStringLiteral("idtech3-bsp"))
		|| slopmap3.versionProbeArguments != QStringList{QStringLiteral("--version")}) {
		return fail("Expected SlopMap3 capability flags and its --version probe.");
	}
	// Retired ids are explained, never resolved silently.
	if (slopstudio::compilerToolDescriptorForId(QStringLiteral("q3map2"))
		|| slopstudio::renamedCompilerId(QStringLiteral("q3map2")) != QStringLiteral("slopmap3")
		|| slopstudio::renamedCompilerId(QStringLiteral("ERICW_QBSP")) != QStringLiteral("slopmap2-bsp")
		|| !slopstudio::renamedCompilerId(QStringLiteral("zdbsp")).isEmpty()
		|| !slopstudio::unknownCompilerToolIdText(QStringLiteral("ericw-light")).contains(QStringLiteral("slopmap2-light"))) {
		return fail("Expected retired ericw-tools/q3map2 ids to map to their SlopMap2/SlopMap3 names in messages only.");
	}

	const QString overridePath = root.filePath(QStringLiteral("custom-qbsp"));
	if (!touchFile(overridePath)) {
		return fail("Expected fake override executable.");
	}
	slopstudio::CompilerRegistryOptions options;
	options.workspaceRootPath = tempDir.path();
	options.probeVersions = false;
	options.executableOverrides.push_back({QStringLiteral("slopmap2-bsp"), overridePath});
	const slopstudio::CompilerRegistrySummary overrideSummary = slopstudio::discoverCompilerTools(options);
	bool overrideApplied = false;
	for (const slopstudio::CompilerToolDiscovery& discovery : overrideSummary.tools) {
		if (discovery.descriptor.id == QStringLiteral("slopmap2-bsp")) {
			overrideApplied = discovery.executablePathOverridden && discovery.executablePath == QDir::cleanPath(overridePath);
		}
	}
	if (!overrideApplied) {
		return fail("Expected configured executable override to win discovery.");
	}

	const QString notAnExecutable = root.filePath(QStringLiteral("not-an-executable.bin"));
	if (!touchFile(notAnExecutable)) {
		return fail("Expected non-executable fixture.");
	}
	slopstudio::CompilerRegistryOptions probeOptions;
	probeOptions.workspaceRootPath = tempDir.path();
	probeOptions.probeVersions = true;
	probeOptions.versionProbeStartTimeoutMs = 750;
	probeOptions.versionProbeTimeoutMs = 4000;
	probeOptions.executableOverrides.push_back({QStringLiteral("zdbsp"), QCoreApplication::applicationFilePath()});
	probeOptions.executableOverrides.push_back({QStringLiteral("slopmap3"), QCoreApplication::applicationFilePath()});
	probeOptions.executableOverrides.push_back({QStringLiteral("zokumbsp"), notAnExecutable});
	const slopstudio::CompilerRegistrySummary probeSummary = slopstudio::discoverCompilerTools(probeOptions);

	const slopstudio::CompilerToolDiscovery* zdbspProbe = discoveryById(probeSummary.tools, QStringLiteral("zdbsp"));
	if (!zdbspProbe
		|| zdbspProbe->versionProbeOutcome != slopstudio::CompilerVersionProbeOutcome::Probed
		|| !zdbspProbe->versionAvailable
		|| !zdbspProbe->versionText.contains(QStringLiteral("ZDBSP 1.19"))) {
		return fail("Expected a recognizable version banner to be reported as probed.");
	}
	const slopstudio::CompilerToolDiscovery* slopmap3Probe = discoveryById(probeSummary.tools, QStringLiteral("slopmap3"));
	if (!slopmap3Probe
		|| slopmap3Probe->versionProbeOutcome != slopstudio::CompilerVersionProbeOutcome::Inferred
		|| slopmap3Probe->versionAvailable
		|| slopmap3Probe->versionProbeExitCode != 0) {
		return fail("Expected output without a version banner to be reported as inferred, not successful.");
	}
	const slopstudio::CompilerToolDiscovery* zokumProbe = discoveryById(probeSummary.tools, QStringLiteral("zokumbsp"));
	if (!zokumProbe
		|| zokumProbe->versionProbeOutcome != slopstudio::CompilerVersionProbeOutcome::Failed
		|| zokumProbe->versionAvailable) {
		return fail("Expected an unusable probe target to be reported as failed.");
	}
	const slopstudio::CompilerToolDiscovery* lightpreviewProbe = discoveryById(probeSummary.tools, QStringLiteral("slopmap2-hub"));
	if (!lightpreviewProbe
		|| lightpreviewProbe->versionProbeAttempted
		|| lightpreviewProbe->versionProbeOutcome != slopstudio::CompilerVersionProbeOutcome::NotAttempted) {
		return fail("Expected the GUI hub helper never to be launched by a probe.");
	}
	if (!slopstudio::compilerRegistrySummaryText(probeSummary).contains(slopstudio::compilerVersionProbeOutcomeText(slopstudio::CompilerVersionProbeOutcome::Probed))) {
		return fail("Expected the registry report to state the version probe outcome.");
	}

	// QuakeC compilers are the user's own: nothing bundled, so no source folder and no warning
	// about a missing one; FrikQCC, whose switches are unconfirmed, is never launched by a probe.
	const slopstudio::CompilerToolDescriptor* fteqcc = descriptorById(descriptors, QStringLiteral("fteqcc"));
	const slopstudio::CompilerToolDescriptor* gmqcc = descriptorById(descriptors, QStringLiteral("gmqcc"));
	const slopstudio::CompilerToolDescriptor* frikqcc = descriptorById(descriptors, QStringLiteral("frikqcc"));
	if (!fteqcc || !gmqcc || !frikqcc || !fteqcc->sourcePath.isEmpty() || !fteqcc->candidateRelativePaths.isEmpty()
		|| fteqcc->integrationId != QStringLiteral("quakec") || !fteqcc->executableNames.join(QLatin1Char(' ')).contains(QStringLiteral("fteqcc64"))
		|| fteqcc->versionProbeArguments != QStringList {QStringLiteral("--version")} || frikqcc->versionProbeSupported) {
		return fail("Expected user-installed FTEQCC, GMQCC and FrikQCC descriptors with no bundled source.");
	}
	const slopstudio::CompilerToolDiscovery* fteqccDiscovery = discoveryById(summary.tools, QStringLiteral("fteqcc"));
	if (!fteqccDiscovery || fteqccDiscovery->sourceAvailable || !fteqccDiscovery->sourcePath.isEmpty()
		|| fteqccDiscovery->warnings.join('\n').contains(QStringLiteral("source directory is missing"))
		|| (!fteqccDiscovery->executableAvailable && !fteqccDiscovery->warnings.join('\n').contains(QStringLiteral("does not bundle")))) {
		return fail("Expected a user-installed compiler to report no source folder and to say it is not bundled.");
	}

	// An ordinary project holds no compiler sources. A bundled compiler whose program
	// is found raises no warning about the source folder, or every run in such a
	// project would end Warning; one with neither program nor source still says so.
	QTemporaryDir plainProject;
	if (!plainProject.isValid()) {
		return fail("Expected a temporary project folder.");
	}
	slopstudio::CompilerRegistryOptions plainOptions;
	plainOptions.workspaceRootPath = plainProject.path();
	plainOptions.probeVersions = false;
	plainOptions.executableOverrides.push_back({QStringLiteral("slopmap2-bsp"), QCoreApplication::applicationFilePath()});
	const slopstudio::CompilerRegistrySummary plainSummary = slopstudio::discoverCompilerTools(plainOptions);
	const slopstudio::CompilerToolDiscovery* plainBsp = discoveryById(plainSummary.tools, QStringLiteral("slopmap2-bsp"));
	if (!plainBsp || plainBsp->sourceAvailable || !plainBsp->executableAvailable
		|| plainBsp->warnings.join('\n').contains(QStringLiteral("source directory is missing"))) {
		return fail("Expected a found compiler in a project without sources to raise no missing-source warning.");
	}
	const slopstudio::CompilerToolDiscovery* plainZdbsp = discoveryById(plainSummary.tools, QStringLiteral("zdbsp"));
	if (plainZdbsp && !plainZdbsp->executableAvailable && !plainZdbsp->sourceAvailable
		&& !plainZdbsp->warnings.join('\n').contains(QStringLiteral("source directory is missing"))) {
		return fail("Expected a compiler with neither program nor source to say its source is missing.");
	}

	// `compiler list` probes from wherever it is run. A QuakeC compiler given no source compiles
	// the progs.src in its working folder, so the probe must run somewhere else.
	QTemporaryDir callerFolder;
	if (!callerFolder.isValid() || !touchFile(QDir(callerFolder.path()).filePath(QStringLiteral("progs.src")))) {
		return fail("Expected a caller folder with a progs.src.");
	}
	const QString previousFolder = QDir::currentPath();
	QDir::setCurrent(callerFolder.path());
	qputenv("SLOPSTUDIO_FAKE_QCC_BANNER", "1");
	slopstudio::CompilerRegistryOptions qccProbeOptions;
	qccProbeOptions.workspaceRootPath = tempDir.path();
	qccProbeOptions.probeVersions = true;
	qccProbeOptions.versionProbeTimeoutMs = 4000;
	qccProbeOptions.executableOverrides.push_back({QStringLiteral("fteqcc"), QCoreApplication::applicationFilePath()});
	const slopstudio::CompilerRegistrySummary qccProbe = slopstudio::discoverCompilerTools(qccProbeOptions);
	qunsetenv("SLOPSTUDIO_FAKE_QCC_BANNER");
	QDir::setCurrent(previousFolder);
	const slopstudio::CompilerToolDiscovery* fteqccProbe = discoveryById(qccProbe.tools, QStringLiteral("fteqcc"));
	if (!fteqccProbe || !fteqccProbe->versionProbeAttempted) {
		return fail("Expected the configured FTEQCC to be probed.");
	}
	if (QFileInfo::exists(QDir(callerFolder.path()).filePath(QStringLiteral("progs.dat")))) {
		return fail("Expected the version probe never to run in the caller's folder, where a QuakeC compiler would build its progs.");
	}
	if (fteqccProbe->versionProbeOutcome != slopstudio::CompilerVersionProbeOutcome::Probed || !fteqccProbe->versionText.startsWith(QStringLiteral("FTEQCC: 6363"))) {
		return fail("Expected FTEQCC's version line, which has no dotted number, to be read as its banner.");
	}

	// The banner a real FTEQCC printed: a build date only.
	qputenv("SLOPSTUDIO_FAKE_QCC_BANNER", "real");
	const slopstudio::CompilerRegistrySummary realBannerProbe = slopstudio::discoverCompilerTools(qccProbeOptions);
	const slopstudio::CompilerToolDiscovery* realBanner = discoveryById(realBannerProbe.tools, QStringLiteral("fteqcc"));
	if (!realBanner || realBanner->versionProbeOutcome != slopstudio::CompilerVersionProbeOutcome::Probed || realBanner->versionText != QStringLiteral("FTEQCC: Oct  5 2026")) {
		qunsetenv("SLOPSTUDIO_FAKE_QCC_BANNER");
		return fail("Expected a real FTEQCC's date-only banner to be read as its version.");
	}

#if defined(Q_OS_WIN)
	// A fteqcc.cmd wrapper (one that runs a Linux FTEQCC through WSL, say) is found in a search
	// folder when there is no fteqcc.exe, and its probe may take longer than a program's: here it
	// answers after 1.5 s, past the 1 s a program is given.
	if (QStandardPaths::findExecutable(QStringLiteral("fteqcc.exe")).isEmpty() && QStandardPaths::findExecutable(QStringLiteral("fteqcc64.exe")).isEmpty()) {
		QTemporaryDir wrapperFolder;
		const QString wrapper = QDir(wrapperFolder.path()).filePath(QStringLiteral("fteqcc.cmd"));
		QFile script(wrapper);
		if (!wrapperFolder.isValid() || !script.open(QIODevice::WriteOnly)) {
			qunsetenv("SLOPSTUDIO_FAKE_QCC_BANNER");
			return fail("Expected a wrapper script fixture.");
		}
		script.write(QStringLiteral("@\"%1\" %*\r\n").arg(QDir::toNativeSeparators(QCoreApplication::applicationFilePath())).toLocal8Bit());
		script.close();
		qputenv("SLOPSTUDIO_FAKE_QCC_DELAY_MS", "1500");
		slopstudio::CompilerRegistryOptions wrapperOptions;
		wrapperOptions.workspaceRootPath = tempDir.path();
		wrapperOptions.probeVersions = true;
		wrapperOptions.versionProbeTimeoutMs = 1000;
		wrapperOptions.extraSearchPaths = {wrapperFolder.path()};
		const slopstudio::CompilerRegistrySummary wrapperProbe = slopstudio::discoverCompilerTools(wrapperOptions);
		wrapperOptions.extraSearchPaths.clear();
		wrapperOptions.executableOverrides.push_back({QStringLiteral("fteqcc"), QCoreApplication::applicationFilePath()});
		const slopstudio::CompilerRegistrySummary slowProgramProbe = slopstudio::discoverCompilerTools(wrapperOptions);
		qunsetenv("SLOPSTUDIO_FAKE_QCC_DELAY_MS");
		const slopstudio::CompilerToolDiscovery* wrapped = discoveryById(wrapperProbe.tools, QStringLiteral("fteqcc"));
		if (!wrapped || !wrapped->executableAvailable || QFileInfo(wrapped->executablePath) != QFileInfo(wrapper)
			|| wrapped->versionProbeOutcome != slopstudio::CompilerVersionProbeOutcome::Probed || wrapped->versionText != QStringLiteral("FTEQCC: Oct  5 2026")) {
			qunsetenv("SLOPSTUDIO_FAKE_QCC_BANNER");
			return fail("Expected a fteqcc.cmd wrapper in a search folder to be found and probed, with longer to answer than a program.");
		}
		const slopstudio::CompilerToolDiscovery* slowProgram = discoveryById(slowProgramProbe.tools, QStringLiteral("fteqcc"));
		if (!slowProgram || slowProgram->versionProbeOutcome != slopstudio::CompilerVersionProbeOutcome::Failed) {
			qunsetenv("SLOPSTUDIO_FAKE_QCC_BANNER");
			return fail("Expected a program that answers its probe late to time out where a wrapper script would not.");
		}
	}
#endif
	qunsetenv("SLOPSTUDIO_FAKE_QCC_BANNER");

	return EXIT_SUCCESS;
}
