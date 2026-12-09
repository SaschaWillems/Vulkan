/*
 * Copyright (C) 2018 by Sascha Willems - www.saschawillems.de
 *
 * Copyright (C) 2026 by luzehui
 *
 * This code is licensed under the MIT license (MIT) (http://opensource.org/licenses/MIT)
 */
#include "vulkanexamplebase.h"
#include "VulkanTexture.h"
#include <algorithm>
#include <array>
#include <cmath>

class VulkanExample : public VulkanExampleBase
{
public:
	struct Date {
		int year = 2026, month = 11, day = 5;
		static bool leap(int y) { return y % 4 == 0 && (y % 100 != 0 || y % 400 == 0); }
		int daysInMonth() const {
			static const int days[] = {31,28,31,30,31,30,31,31,30,31,30,31};
			return days[month - 1] + (month == 2 && leap(year) ? 1 : 0);
		}
		Date next() const {
			Date d = *this;
			if (++d.day > d.daysInMonth()) {
				d.day = 1;
				if (++d.month > 12) { d.month = 1; ++d.year; }
			}
			return d;
		}
		Date previous() const {
			Date d = *this;
			if (--d.day == 0) {
				if (--d.month == 0) { d.month = 12; --d.year; }
				d.day = d.daysInMonth();
			}
			return d;
		}
		glm::ivec4 shaderData() const { return {year, month, day, weekday()}; }
		int weekday() const {
			static const int offsets[] = {0,3,2,5,0,3,5,1,4,6,2,4};
			int y = year - (month < 3 ? 1 : 0);
			return (y + y / 4 - y / 100 + y / 400 + offsets[month - 1] + day) % 7;
		}
	};

	struct CalendarState {
		Date date;
		bool automatic = true, dragging = false, animating = false;
		int direction = 1;
		float progress = 0, hold = 0, duration = 1.15f, interval = 2.4f;
		float start = 0, target = 1, elapsed = 0;

		Date front() const { return direction > 0 ? date : date.previous(); }
		Date underneath() const { return direction > 0 ? date.next() : date; }
		float curl() const { return direction > 0 ? progress : 1 - progress; }

		void settle(float destination) {
			start = progress; target = destination; elapsed = 0;
			animating = true; dragging = false; hold = 0;
		}
		void turn(int step) {
			if (animating || dragging) return;
			direction = step; progress = 0; settle(1);
		}
		void beginDrag() {
			if (animating) return;
			direction = 1; dragging = true; hold = 0;
		}
		void release() { if (dragging) settle(progress > 0.32f ? 1.0f : 0.0f); }
		void tick(float dt) {
			dt = std::max(0.0f, std::min(dt, 0.1f));
			if (animating) {
				elapsed += dt;
				float t = std::min(1.0f, elapsed / (duration * std::max(0.15f, std::abs(target - start))));
				float eased = t * t * (3.0f - 2.0f * t);
				progress = start + (target - start) * eased;
				if (t >= 1) {
					if (target == 1) date = direction > 0 ? date.next() : date.previous();
					progress = 0; direction = 1; animating = false; hold = 0;
				}
			} else if (automatic && !dragging) {
				hold += dt;
				if (hold >= interval) turn(1);
			}
		}
	};

	struct alignas(16) Parameters {
		glm::vec4 viewport;
		glm::ivec4 frontDate;
		glm::ivec4 nextDate;
		glm::vec4 style;
	};
	static_assert(sizeof(Parameters) == 64, "Must match the GLSL push constant layout");

	CalendarState calendarState;
	vks::Texture2D atlas;
	VkPipeline pipeline = VK_NULL_HANDLE;
	VkPipelineLayout pipelineLayout = VK_NULL_HANDLE;
	VkDescriptorSetLayout descriptorSetLayout = VK_NULL_HANDLE;
	VkDescriptorSet descriptorSet = VK_NULL_HANDLE;
	float curlRadius = 0.075f;
	float curlAngle = 0.68f;
	float shadowStrength = 1.0f;
	bool pointerWasDown = false;
	glm::vec2 dragStart{};
	float dragProgress = 0;
	bool touchHeld = false;
#if defined(VK_USE_PLATFORM_OHOS)
	std::chrono::steady_clock::time_point lastFrameTime{};
#endif

	VulkanExample() : VulkanExampleBase() {
		title = "Calendar page curl";
		settings.vsync = true;
		settings.overlay = true;
	}
	~VulkanExample() {
		if (device) {
			vkDestroyPipeline(device, pipeline, nullptr);
			vkDestroyPipelineLayout(device, pipelineLayout, nullptr);
			vkDestroyDescriptorSetLayout(device, descriptorSetLayout, nullptr);
			atlas.destroy();
		}
	}

	void loadAssets() {
		atlas.loadFromFile(getAssetPath() + "textures/calendar_atlas_r8.ktx", VK_FORMAT_R8_UNORM, vulkanDevice, queue);
	}

	void setupDescriptors() {
		auto binding = vks::initializers::descriptorSetLayoutBinding(VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, VK_SHADER_STAGE_FRAGMENT_BIT, 0);
		auto setInfo = vks::initializers::descriptorSetLayoutCreateInfo(&binding, 1);
		VK_CHECK_RESULT(vkCreateDescriptorSetLayout(device, &setInfo, nullptr, &descriptorSetLayout));
		auto size = vks::initializers::descriptorPoolSize(VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1);
		auto poolInfo = vks::initializers::descriptorPoolCreateInfo(1, &size, 1);
		VK_CHECK_RESULT(vkCreateDescriptorPool(device, &poolInfo, nullptr, &descriptorPool));
		auto alloc = vks::initializers::descriptorSetAllocateInfo(descriptorPool, &descriptorSetLayout, 1);
		VK_CHECK_RESULT(vkAllocateDescriptorSets(device, &alloc, &descriptorSet));
		auto write = vks::initializers::writeDescriptorSet(descriptorSet, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 0, &atlas.descriptor);
		vkUpdateDescriptorSets(device, 1, &write, 0, nullptr);
	}

	void preparePipelines() {
		auto range = vks::initializers::pushConstantRange(VK_SHADER_STAGE_FRAGMENT_BIT, sizeof(Parameters), 0);
		auto layoutInfo = vks::initializers::pipelineLayoutCreateInfo(&descriptorSetLayout, 1);
		layoutInfo.pushConstantRangeCount = 1;
		layoutInfo.pPushConstantRanges = &range;
		VK_CHECK_RESULT(vkCreatePipelineLayout(device, &layoutInfo, nullptr, &pipelineLayout));
		auto input = vks::initializers::pipelineVertexInputStateCreateInfo();
		auto assembly = vks::initializers::pipelineInputAssemblyStateCreateInfo(VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST, 0, VK_FALSE);
		auto raster = vks::initializers::pipelineRasterizationStateCreateInfo(VK_POLYGON_MODE_FILL, VK_CULL_MODE_NONE, VK_FRONT_FACE_COUNTER_CLOCKWISE);
		auto blendAttachment = vks::initializers::pipelineColorBlendAttachmentState(0xf, VK_FALSE);
		auto blend = vks::initializers::pipelineColorBlendStateCreateInfo(1, &blendAttachment);
		auto depth = vks::initializers::pipelineDepthStencilStateCreateInfo(VK_FALSE, VK_FALSE, VK_COMPARE_OP_ALWAYS);
		auto viewport = vks::initializers::pipelineViewportStateCreateInfo(1, 1);
		auto samples = vks::initializers::pipelineMultisampleStateCreateInfo(VK_SAMPLE_COUNT_1_BIT);
		std::vector<VkDynamicState> states = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
		auto dynamic = vks::initializers::pipelineDynamicStateCreateInfo(states);
		std::array<VkPipelineShaderStageCreateInfo, 2> shaders = {
			loadShader(getShaderBasePath() + "glsl/calendar/calendar.vert.spv", VK_SHADER_STAGE_VERTEX_BIT),
			loadShader(getShaderBasePath() + "glsl/calendar/calendar.frag.spv", VK_SHADER_STAGE_FRAGMENT_BIT)
		};
		auto info = vks::initializers::pipelineCreateInfo(pipelineLayout, renderPass);
		info.pVertexInputState = &input;
		info.pInputAssemblyState = &assembly;
		info.pRasterizationState = &raster;
		info.pColorBlendState = &blend;
		info.pDepthStencilState = &depth;
		info.pViewportState = &viewport;
		info.pMultisampleState = &samples;
		info.pDynamicState = &dynamic;
		info.stageCount = static_cast<uint32_t>(shaders.size());
		info.pStages = shaders.data();
		VK_CHECK_RESULT(vkCreateGraphicsPipelines(device, pipelineCache, 1, &info, nullptr, &pipeline));
	}

	void prepare() override {
		VulkanExampleBase::prepare();
		loadAssets();
		setupDescriptors();
		preparePipelines();
		prepared = true;
	}

	glm::vec2 scenePosition() const {
		float scale = std::min(float(height), float(width) / 0.72f);
		return (mouseState.position - glm::vec2(width, height) * 0.5f) / scale;
	}

	void updateInput() {
		bool down = mouseState.buttons.left;
		bool captured = settings.overlay && ui.visible && ImGui::GetIO().WantCaptureMouse;
		glm::vec2 p = scenePosition();
		if (down && !pointerWasDown && !captured) {
			if (p.x > 0.06f && p.x < 0.26f && p.y > -0.32f && p.y < -0.08f) {
				dragStart = p;
				dragProgress = calendarState.progress;
				calendarState.beginDrag();
			}
		}
		if (down && calendarState.dragging) {
			glm::vec2 direction(-std::cos(curlAngle), std::sin(curlAngle));
			float distance = glm::dot(p - dragStart, direction);
			calendarState.progress = std::max(0.0f, std::min(1.0f, dragProgress + distance / 0.66f));
		}
		if (!down && pointerWasDown) calendarState.release();
		pointerWasDown = down;
	}

	void mouseMoved(double, double, bool& handled) override { handled = true; }

	void cancelDrag() {
		touchHeld = false;
		pointerWasDown = false;
		mouseState.buttons.left = false;
		if (calendarState.dragging) calendarState.settle(0);
	}

	void windowResized() override { cancelDrag(); }

#if defined(VK_USE_PLATFORM_ANDROID_KHR)
	static void handleAppCommand(android_app* app, int32_t command) {
		auto* sample = static_cast<VulkanExample*>(app->userData);
		if (command == APP_CMD_TERM_WINDOW) {
			sample->prepared = false;
			sample->cancelDrag();
			if (sample->device) {
				VK_CHECK_RESULT(vkDeviceWaitIdle(sample->device));
				sample->swapChain.cleanup();
			}
			return;
		}
		if (command == APP_CMD_INIT_WINDOW && sample->device && app->window) {
			// UI preparation reapplies DPI scaling.
			if (!sample->prepared) {
				sample->swapChain.initSurface(app->window);
				sample->prepared = true;
				sample->windowResize();
			}
		} else {
			VulkanExampleBase::handleAppCommand(app, command);
		}
	}

	static int32_t handleAppInput(android_app* app, AInputEvent* event) {
		if (AInputEvent_getType(event) != AINPUT_EVENT_TYPE_MOTION ||
			(AInputEvent_getSource(event) & AINPUT_SOURCE_JOYSTICK) == AINPUT_SOURCE_JOYSTICK)
			return VulkanExampleBase::handleAppInput(app, event);
		auto* sample = static_cast<VulkanExample*>(app->userData);
		int action = AMotionEvent_getAction(event) & AMOTION_EVENT_ACTION_MASK;
		if (action == AMOTION_EVENT_ACTION_POINTER_DOWN || action == AMOTION_EVENT_ACTION_POINTER_UP) return 1;
		sample->mouseState.position = {AMotionEvent_getX(event, 0), AMotionEvent_getY(event, 0)};
		if (action == AMOTION_EVENT_ACTION_DOWN) sample->touchHeld = true;
		if (action == AMOTION_EVENT_ACTION_UP || action == AMOTION_EVENT_ACTION_CANCEL) sample->touchHeld = false;
		if (action == AMOTION_EVENT_ACTION_CANCEL && sample->calendarState.dragging) sample->calendarState.settle(0);
		sample->mouseState.buttons.left = sample->touchHeld;
		return 1;
	}
#elif defined(VK_USE_PLATFORM_OHOS)
	static void handleAppInput(OH_NativeXComponent* component, void* window, void* user) {
		OH_NativeXComponent_TouchEvent event{};
		if (OH_NativeXComponent_GetTouchEvent(component, window, &event) != OH_NATIVEXCOMPONENT_RESULT_SUCCESS) return;
		auto* sample = static_cast<VulkanExample*>(user);
		sample->mouseState.position = {event.x, event.y};
		if (event.type == OH_NATIVEXCOMPONENT_DOWN) sample->touchHeld = true;
		if (event.type == OH_NATIVEXCOMPONENT_UP || event.type == OH_NATIVEXCOMPONENT_CANCEL) sample->touchHeld = false;
		if (event.type == OH_NATIVEXCOMPONENT_CANCEL && sample->calendarState.dragging) sample->calendarState.settle(0);
		sample->mouseState.buttons.left = sample->touchHeld;
	}
#endif
	void keyPressed(uint32_t key) override {
		if (key == KEY_SPACE) calendarState.turn(1);
#if defined(KEY_KPSUB)
		if (key == KEY_KPSUB) calendarState.turn(-1);
#endif
#if defined(KEY_A)
		if (key == KEY_A) {
			calendarState.automatic = !calendarState.automatic;
			calendarState.hold = 0;
		}
#endif
	}
	void buildCommandBuffer() {
		Parameters params{
			glm::vec4(width, height, calendarState.curl(), curlRadius),
			calendarState.front().shaderData(), calendarState.underneath().shaderData(),
			glm::vec4(shadowStrength, curlAngle, 0.0f, 0.0f)
		};
		VkCommandBuffer cmd = drawCmdBuffers[currentBuffer];
		auto begin = vks::initializers::commandBufferBeginInfo();
		VK_CHECK_RESULT(vkBeginCommandBuffer(cmd, &begin));
		VkClearValue clears[2]{};
		clears[0].color = {{0.93f, 0.93f, 0.89f, 1.0f}};
		clears[1].depthStencil = {1.0f, 0};
		auto pass = vks::initializers::renderPassBeginInfo();
		pass.renderPass = renderPass;
		pass.framebuffer = frameBuffers[currentImageIndex];
		pass.renderArea.extent = {width, height};
		pass.clearValueCount = 2;
		pass.pClearValues = clears;
		vkCmdBeginRenderPass(cmd, &pass, VK_SUBPASS_CONTENTS_INLINE);
		auto viewport = vks::initializers::viewport(float(width), float(height), 0.0f, 1.0f);
		auto scissor = vks::initializers::rect2D(width, height, 0, 0);
		vkCmdSetViewport(cmd, 0, 1, &viewport);
		vkCmdSetScissor(cmd, 0, 1, &scissor);
		vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline);
		vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipelineLayout, 0, 1, &descriptorSet, 0, nullptr);
		vkCmdPushConstants(cmd, pipelineLayout, VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(params), &params);
		vkCmdDraw(cmd, 3, 1, 0, 0);
		drawUI(cmd);
		vkCmdEndRenderPass(cmd);
		VK_CHECK_RESULT(vkEndCommandBuffer(cmd));
	}

	void render() override {
		if (!prepared) return;
#if defined(VK_USE_PLATFORM_OHOS)
		auto now = std::chrono::steady_clock::now();
		// Include time spent outside the render callback.
		if (lastFrameTime.time_since_epoch().count()) {
			frameTimer = std::chrono::duration<float>(now - lastFrameTime).count();
		}
		lastFrameTime = now;
#endif
#if defined(VK_USE_PLATFORM_ANDROID_KHR)
		if (!androidApp->window) return;
		int32_t nativeWidth = ANativeWindow_getWidth(androidApp->window);
		int32_t nativeHeight = ANativeWindow_getHeight(androidApp->window);
		if (nativeWidth <= 0 || nativeHeight <= 0) return;
		// Rotation does not always invalidate the swapchain.
		if (width != uint32_t(nativeWidth) || height != uint32_t(nativeHeight)) {
			windowResize();
			return;
		}
#endif
#if defined(VK_USE_PLATFORM_ANDROID_KHR) || defined(VK_USE_PLATFORM_OHOS)
		mouseState.buttons.left = touchHeld;
#endif
		resized = false;
		prepareFrame();
		// OUT_OF_DATE rebuilds the swapchain without acquiring an image.
		if (resized) return;
#if defined(VK_USE_PLATFORM_ANDROID_KHR) || defined(VK_USE_PLATFORM_OHOS)
		// Android UI updates clear the button state.
		mouseState.buttons.left = touchHeld;
#endif
		updateInput();
		if (!paused) calendarState.tick(frameTimer);
		buildCommandBuffer();
		submitFrame();
	}

	void OnUpdateUIOverlay(vks::UIOverlay* overlay) override {
		if (overlay->header("Calendar")) {
			overlay->text("Date: %04d-%02d-%02d", calendarState.date.year, calendarState.date.month, calendarState.date.day);
			if (overlay->checkBox("Auto flip", &calendarState.automatic)) calendarState.hold = 0;
			ImGui::SameLine();
			overlay->checkBox("Pause", &paused);
			if (overlay->button("Previous")) { calendarState.turn(-1); paused = false; }
			ImGui::SameLine();
			if (overlay->button("Next")) { calendarState.turn(1); paused = false; }
		}
		ImGui::SetNextTreeNodeOpen(false, ImGuiCond_FirstUseEver);
		if (overlay->header("Parameters")) {
			overlay->sliderFloat("Curl radius", &curlRadius, 0.025f, 0.16f);
			float angle = glm::degrees(curlAngle);
			if (overlay->sliderFloat("Angle (degrees)", &angle, 20.0f, 65.0f)) curlAngle = glm::radians(angle);
			overlay->sliderFloat("Shadow", &shadowStrength, 0.0f, 1.5f);
			overlay->sliderFloat("Flip time (s)", &calendarState.duration, 0.3f, 3.0f);
			overlay->sliderFloat("Interval (s)", &calendarState.interval, 0.5f, 5.0f);
			if (overlay->button("Reset")) {
				calendarState = CalendarState{};
				curlRadius = 0.075f;
				curlAngle = 0.68f;
				shadowStrength = 1.0f;
				paused = false;
			}
		}
	}
};

VULKAN_EXAMPLE_MAIN()
